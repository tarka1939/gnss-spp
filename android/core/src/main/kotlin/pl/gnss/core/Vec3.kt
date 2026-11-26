package pl.gnss.core

import kotlin.math.abs
import kotlin.math.sqrt

data class Vec3(val x: Double, val y: Double, val z: Double) {
    operator fun plus(o: Vec3) = Vec3(x + o.x, y + o.y, z + o.z)
    operator fun minus(o: Vec3) = Vec3(x - o.x, y - o.y, z - o.z)
    operator fun times(k: Double) = Vec3(x * k, y * k, z * k)
    operator fun div(k: Double) = Vec3(x / k, y / k, z / k)
    fun norm() = sqrt(x * x + y * y + z * z)

    companion object {
        val ZERO = Vec3(0.0, 0.0, 0.0)
    }
}

/** Small dense linear algebra for the (at most 5x5) normal equations. */
object Linear {
    /** Solves a*x = b by Gaussian elimination with full pivoting; null if (numerically) singular. */
    fun solve(a: Array<DoubleArray>, b: DoubleArray): DoubleArray? {
        val n = b.size
        val m = Array(n) { a[it].copyOf() }
        val x = b.copyOf()
        val colPerm = IntArray(n) { it }
        var maxAbs = 0.0
        for (r in 0 until n) for (c in 0 until n) maxAbs = maxOf(maxAbs, abs(m[r][c]))
        val tol = maxAbs * n * 2.220446049250313e-16
        for (k in 0 until n) {
            var pr = k
            var pc = k
            var best = 0.0
            for (r in k until n) for (c in k until n) if (abs(m[r][c]) > best) {
                best = abs(m[r][c]); pr = r; pc = c
            }
            if (best <= tol) return null
            if (pr != k) {
                val t = m[pr]; m[pr] = m[k]; m[k] = t
                val tb = x[pr]; x[pr] = x[k]; x[k] = tb
            }
            if (pc != k) {
                for (r in 0 until n) { val t = m[r][pc]; m[r][pc] = m[r][k]; m[r][k] = t }
                val t = colPerm[pc]; colPerm[pc] = colPerm[k]; colPerm[k] = t
            }
            for (r in k + 1 until n) {
                val f = m[r][k] / m[k][k]
                if (f == 0.0) continue
                for (c in k until n) m[r][c] -= f * m[k][c]
                x[r] -= f * x[k]
            }
        }
        val y = DoubleArray(n)
        for (k in n - 1 downTo 0) {
            var s = x[k]
            for (c in k + 1 until n) s -= m[k][c] * y[c]
            y[k] = s / m[k][k]
        }
        val out = DoubleArray(n)
        for (k in 0 until n) out[colPerm[k]] = y[k]
        return out
    }

    /** Inverse by solving for the unit vectors; null if singular. */
    fun invert(a: Array<DoubleArray>): Array<DoubleArray>? {
        val n = a.size
        val cols = Array(n) { j -> solve(a, DoubleArray(n) { if (it == j) 1.0 else 0.0 }) ?: return null }
        return Array(n) { r -> DoubleArray(n) { c -> cols[c][r] } }
    }
}
