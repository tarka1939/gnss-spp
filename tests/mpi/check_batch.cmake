# E3 MPI test (cmake -P): the batch output must equal the serial gnss_spp output byte for byte for every
# rank count and schedule, and a failing job must not stop the others.
# Variables: GNSS_SPP, GNSS_BATCH, MPIEXEC, MPIEXEC_EXTRA (optional), DATA_DIR, WORK_DIR.
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}/serial")

set(OBS "${DATA_DIR}/BOR100POL_2026288_first40ep_MO.rnx")
set(NAV1 "${DATA_DIR}/BRDC00IGS_2026288_GPS.rnx")
set(NAV2 "${DATA_DIR}/BOR100POL_2026288_GN.rnx")
set(MASKS 5 10 15)

# Six jobs: three masks x two navigation files. Reference: the serial CLI.
set(JOBS "")
set(n 0)
foreach(nav "${NAV1}" "${NAV2}")
  foreach(mask ${MASKS})
    math(EXPR n "${n} + 1")
    execute_process(COMMAND "${GNSS_SPP}" --obs "${OBS}" --nav "${nav}" --mask ${mask}
                            --out "${WORK_DIR}/serial/job${n}.csv"
                    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "serial gnss_spp failed for job ${n} (rc=${rc})")
    endif()
    list(APPEND JOBS "job${n}|${nav}|${mask}")
  endforeach()
endforeach()

foreach(ranks 1 2 3)
  foreach(sched static dynamic)
    set(dir "${WORK_DIR}/r${ranks}_${sched}")
    file(MAKE_DIRECTORY "${dir}")
    set(jf "${dir}/jobs.txt")
    file(WRITE "${jf}" "# generated\n")
    foreach(j ${JOBS})
      string(REPLACE "|" ";" f "${j}")
      list(GET f 0 name)
      list(GET f 1 nav)
      list(GET f 2 mask)
      file(APPEND "${jf}" "${OBS} ${nav} ${dir}/${name}.csv mask=${mask}\n")
    endforeach()
    execute_process(COMMAND "${MPIEXEC}" ${MPIEXEC_EXTRA} -n ${ranks} "${GNSS_BATCH}" --jobs "${jf}" --schedule ${sched}
                            --summary "${dir}/summary.csv"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "gnss_batch -n ${ranks} ${sched} failed (rc=${rc})\n${out}\n${err}")
    endif()
    foreach(i RANGE 1 6)
      foreach(suffix ".csv" ".csv.skipped.csv")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                                "${WORK_DIR}/serial/job${i}${suffix}" "${dir}/job${i}${suffix}"
                        RESULT_VARIABLE diff OUTPUT_QUIET ERROR_QUIET)
        if(NOT diff EQUAL 0)
          message(FATAL_ERROR "ranks=${ranks} ${sched}: job${i}${suffix} differs from the serial output")
        endif()
      endforeach()
    endforeach()
    file(STRINGS "${dir}/summary.csv" lines)
    list(LENGTH lines nlines)
    if(NOT nlines EQUAL 7)
      message(FATAL_ERROR "summary.csv should have a header and 6 rows, has ${nlines} lines")
    endif()
  endforeach()
endforeach()

# Failure isolation: job 2 has a missing observation file.
set(dir "${WORK_DIR}/fail")
file(MAKE_DIRECTORY "${dir}")
file(WRITE "${dir}/jobs.txt"
     "${OBS} ${NAV1} ${dir}/ok1.csv\n"
     "${DATA_DIR}/missing_station.rnx ${NAV1} ${dir}/bad.csv\n"
     "${OBS} ${NAV1} ${dir}/ok2.csv mask=15\n")
execute_process(COMMAND "${MPIEXEC}" ${MPIEXEC_EXTRA} -n 2 "${GNSS_BATCH}" --jobs "${dir}/jobs.txt"
                RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(rc EQUAL 0)
  message(FATAL_ERROR "a failed job must give a non-zero exit code")
endif()
if(NOT (EXISTS "${dir}/ok1.csv" AND EXISTS "${dir}/ok2.csv"))
  message(FATAL_ERROR "the good jobs were not processed after a failure")
endif()
if(NOT "${out}${err}" MATCHES "missing_station")
  message(FATAL_ERROR "the failed job is not named in the output:\n${out}\n${err}")
endif()
message(STATUS "MPI batch checks passed")
