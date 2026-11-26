import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.kotlin.jvm)
}

java {
    sourceCompatibility = JavaVersion.VERSION_17
    targetCompatibility = JavaVersion.VERSION_17
}

kotlin {
    compilerOptions { jvmTarget.set(JvmTarget.JVM_17) }
}

dependencies {
    testImplementation(kotlin("test"))
}

tasks.test {
    useJUnit()
    // Fixtures shared with the C++ project (RINEX slice, C++ reference solution).
    systemProperty("gnss.testdata", rootProject.projectDir.parentFile.resolve("tests/data").absolutePath)
    // Optional: the C++ solver binary for the cross-implementation test T4 (skipped when absent).
    val repo = rootProject.projectDir.parentFile
    systemProperty("gnss.cppexe", listOf("build/gnss_spp.exe", "build/gnss_spp").map { repo.resolve(it) }.firstOrNull { it.exists() }?.absolutePath ?: "")
    systemProperty("gnss.outdir", layout.buildDirectory.dir("t4").get().asFile.absolutePath)
    testLogging { events("passed", "failed", "skipped"); showStandardStreams = false }
}
