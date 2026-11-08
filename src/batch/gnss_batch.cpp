// gnss_batch: process many station-days with MPI.
//
//   mpiexec -n P gnss_batch --jobs jobs.txt [--schedule static|dynamic] [--summary summary.csv]
//
// One job per line of the job file (see batch/runner.hpp). Jobs are independent, so the only communication
// is job assignment (dynamic schedule) and the final reduction of the per-job results to rank 0.
//  - static:  job i is processed by rank i mod P.
//  - dynamic: a shared job counter on rank 0 (MPI one-sided fetch-and-add); a rank takes the next job when free.
// Exit code 0 only if every job succeeded; a failed job never stops the others.
#include <mpi.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "batch/runner.hpp"

namespace {

// Result row per job, summed over ranks (each row is filled by exactly one rank, zeros elsewhere).
enum Col { kDone, kOk, kEpochs, kSolved, kSkipped, kRead, kSolve, kWrite, kRank, kCols };

void usage() {
  std::fprintf(stderr, "usage: mpiexec -n P gnss_batch --jobs FILE [--schedule static|dynamic] [--summary CSV]\n");
}

void process(const gnss::RunOptions& job, int index, int rank, std::vector<double>& rows) {
  const gnss::RunSummary s = gnss::runFile(job);
  if (!s.ok) std::fprintf(stderr, "job %d FAILED (%s): %s\n", index + 1, job.obsPath.c_str(), s.error.c_str());
  double* r = &rows[static_cast<std::size_t>(index) * kCols];
  r[kDone] = 1;
  r[kOk] = s.ok ? 1 : 0;
  r[kEpochs] = s.epochs;
  r[kSolved] = s.solved;
  r[kSkipped] = s.skipped;
  r[kRead] = s.readSec;
  r[kSolve] = s.solveSec;
  r[kWrite] = s.writeSec;
  r[kRank] = rank;
}

}  // namespace

int main(int argc, char** argv) {
  int provided = 0;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_MULTIPLE, &provided);
  int rank = 0, size = 1;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  MPI_Comm_size(MPI_COMM_WORLD, &size);

  std::string jobsPath, summaryPath, schedule = "dynamic";
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--jobs" && i + 1 < argc) jobsPath = argv[++i];
    else if (a == "--schedule" && i + 1 < argc) schedule = argv[++i];
    else if (a == "--summary" && i + 1 < argc) summaryPath = argv[++i];
    else jobsPath.clear();
  }
  if (jobsPath.empty() || (schedule != "static" && schedule != "dynamic")) {
    if (rank == 0) usage();
    MPI_Finalize();
    return 2;
  }

  // Every rank reads the (tiny) job file itself: no broadcast needed, and a bad file fails everywhere.
  std::vector<gnss::RunOptions> jobs;
  int jobsOk = 1;
  try {
    jobs = gnss::readJobFile(jobsPath);
  } catch (const std::exception& e) {
    if (rank == 0) std::fprintf(stderr, "error: %s\n", e.what());
    jobsOk = 0;
  }
  if (!jobsOk) {
    MPI_Finalize();
    return 2;
  }
  const int n = static_cast<int>(jobs.size());
  std::vector<double> rows(static_cast<std::size_t>(n) * kCols, 0.0);

  MPI_Barrier(MPI_COMM_WORLD);
  const double t0 = MPI_Wtime();

  if (schedule == "static" || size == 1) {
    for (int i = rank; i < n; i += size) process(jobs[static_cast<std::size_t>(i)], i, rank, rows);
  } else {
    // Shared job counter on rank 0, advanced with an atomic fetch-and-add: every rank (rank 0 included)
    // takes the next job when it is free. Passive-target synchronisation, so rank 0 need not take part.
    long long counter = 0;
    MPI_Win win;
    MPI_Win_create(rank == 0 ? &counter : nullptr, rank == 0 ? sizeof(long long) : 0, sizeof(long long),
                   MPI_INFO_NULL, MPI_COMM_WORLD, &win);
    // MPI implementations without asynchronous progress (MS-MPI) serve one-sided requests only while the
    // target rank is inside an MPI call. Rank 0 computes too, so a helper thread waits in a barrier on a
    // separate communicator: it keeps the progress engine running and returns once every other rank has
    // run out of jobs. Without it, the fetches wait for rank 0 to finish its current job (see ADR-0009).
    MPI_Comm done;
    MPI_Comm_dup(MPI_COMM_WORLD, &done);
    std::thread helper;
    if (rank == 0 && size > 1) helper = std::thread([&] { MPI_Barrier(done); });
    for (;;) {
      const long long one = 1;
      long long mineJob = 0;
      MPI_Win_lock(MPI_LOCK_SHARED, 0, 0, win);
      MPI_Fetch_and_op(&one, &mineJob, MPI_LONG_LONG, 0, 0, MPI_SUM, win);
      MPI_Win_unlock(0, win);
      if (mineJob >= n) break;
      process(jobs[static_cast<std::size_t>(mineJob)], static_cast<int>(mineJob), rank, rows);
    }
    if (rank != 0) MPI_Barrier(done);  // rank 0's part of this barrier is the helper thread
    if (helper.joinable()) helper.join();
    MPI_Barrier(MPI_COMM_WORLD);  // nobody may still be inside the window when it is freed
    MPI_Win_free(&win);
    MPI_Comm_free(&done);
  }

  const double mine = MPI_Wtime() - t0;
  double wall = 0.0;
  MPI_Reduce(&mine, &wall, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
  std::vector<double> all(rows.size(), 0.0);
  if (!rows.empty()) MPI_Reduce(rows.data(), all.data(), static_cast<int>(rows.size()), MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);

  int failed = 0;
  if (rank == 0) {
    double read = 0, solve = 0, write = 0;
    std::ofstream sum;
    if (!summaryPath.empty()) {
      sum.open(summaryPath);
      sum << "job,obs,out,rank,ok,epochs,solved,skipped,read_s,solve_s,write_s\n";
    }
    for (int i = 0; i < n; ++i) {
      const double* r = &all[static_cast<std::size_t>(i) * kCols];
      if (r[kDone] == 0 || r[kOk] == 0) ++failed;
      read += r[kRead];
      solve += r[kSolve];
      write += r[kWrite];
      if (sum.is_open())
        sum << i + 1 << ',' << jobs[static_cast<std::size_t>(i)].obsPath << ',' << jobs[static_cast<std::size_t>(i)].outPath << ','
            << r[kRank] << ',' << r[kOk] << ',' << r[kEpochs] << ',' << r[kSolved] << ',' << r[kSkipped] << ','
            << r[kRead] << ',' << r[kSolve] << ',' << r[kWrite] << '\n';
    }
    std::printf("ranks=%d schedule=%s jobs=%d failed=%d wall_s=%.3f sum_read_s=%.3f sum_solve_s=%.3f sum_write_s=%.3f\n",
                size, schedule.c_str(), n, failed, wall, read, solve, write);
    std::fflush(stdout);
  }
  MPI_Bcast(&failed, 1, MPI_INT, 0, MPI_COMM_WORLD);
  MPI_Finalize();
  return failed == 0 ? 0 : 1;
}
