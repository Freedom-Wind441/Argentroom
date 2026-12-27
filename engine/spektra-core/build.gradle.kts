// Argentroom for Android — engine:spektra-core. GPLv3.
// Android library wrapping the native argentroom engine (libspektra.so, built via
// CMake/NDK) plus the Kotlin facade (SpektraEngine / SpektraParams).
import org.gradle.api.DefaultTask
import org.gradle.api.file.DirectoryProperty
import org.gradle.api.tasks.CacheableTask
import org.gradle.api.tasks.InputDirectory
import org.gradle.api.tasks.OutputDirectory
import org.gradle.api.tasks.PathSensitive
import org.gradle.api.tasks.PathSensitivity
import org.gradle.api.tasks.TaskAction
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest

plugins {
    alias(libs.plugins.android.library)
}

// Lossless canonical source transform; raw format remains an explicit rollback for investigation.
val packSpectra = providers.gradleProperty("spk.packSpectra").map { it.toBooleanStrict() }.orElse(true)

@CacheableTask
abstract class PreparePackedSpectraAssets : DefaultTask() {
    @get:InputDirectory @get:PathSensitive(PathSensitivity.RELATIVE)
    abstract val source: DirectoryProperty
    @get:OutputDirectory
    abstract val outputDirectory: DirectoryProperty

    @TaskAction
    fun prepare() {
        val input = source.get().asFile
        val output = outputDirectory.get().asFile
        val path = "spektra/luts/spectral_upsampling/irradiance_xy_tc.npy"
        val original = input.resolve(path)
        val raw = original.readBytes()
        val sha = MessageDigest.getInstance("SHA-256").digest(raw).joinToString("") { "%02x".format(it) }
        check(raw.size == 5_972_096 &&
            sha == "52f90c724811f5fab80769f8548bf24d08a521eb09e65ab6e016893258d2a783") {
            "Spectra source changed; re-validate the exact packed format instead of blindly packaging it"
        }
        // Only the variant-owned generated output is replaced.
        if (output.exists()) check(output.deleteRecursively())
        check(input.copyRecursively(output, overwrite = true))
        check(output.resolve(path).delete())
        val packed = ByteArray(raw.size + 8)
        byteArrayOf(83, 80, 75, 68, 49, 0, 0, 0).copyInto(packed)
        raw.copyInto(packed, 8)
        val words = ByteBuffer.wrap(packed, 8 + 128, raw.size - 128).slice()
            .order(ByteOrder.LITTLE_ENDIAN).asShortBuffer()
        val count = 192 * 192 * 81
        for (stride in intArrayOf(192 * 81, 81, 1)) {
            val dim = if (stride == 1) 81 else 192
            for (i in count-1 downTo 0) if ((i / stride) % dim != 0) {
                words.put(i, (words.get(i).toInt() - words.get(i-stride).toInt()).toShort())
            }
        }
        // SPKD3: the same modular 3D residual, then ZigZag and two 4-bit
        // symbols per byte. Larger residuals use symbol 15 and two planar
        // extension bytes. Planar high bytes Deflate far better than interleaved
        // 16-bit escapes, without dropping any source bit.
        fun zigzag(i: Int): Int {
            val signed = words.get(i).toInt()
            return (signed shl 1) xor (signed shr 31)
        }
        val escapeCount = (0 until count).count { zigzag(it) >= 15 }
        val nibbleBytes = count / 2
        val compact = ByteArray(8 + 128 + nibbleBytes + 2 * escapeCount)
        byteArrayOf(83, 80, 75, 68, 51, 0, 0, 0).copyInto(compact)
        raw.copyInto(compact, 8, 0, 128)
        val escapeStart = 8 + 128 + nibbleBytes
        var escape = 0
        for (i in 0 until count) {
            val z = zigzag(i)
            val symbol = minOf(z, 15)
            val pos = 8 + 128 + i / 2
            compact[pos] = (compact[pos].toInt() or (symbol shl ((i and 1) * 4))).toByte()
            if (z >= 15) {
                val value = z - 15
                compact[escapeStart + escape] = value.toByte()
                compact[escapeStart + escapeCount + escape] = (value ushr 8).toByte()
                escape++
            }
        }
        check(escape == escapeCount)
        val target = output.resolve(path.removeSuffix(".npy") + ".spkdelta")
        target.writeBytes(compact)
        logger.lifecycle("Packed SPKD3 spectra (original SHA-256 $sha); ${compact.size} bytes before APK Deflate")
    }
}

android {
    namespace = "com.argentroom.engine"
    if (packSpectra.get()) sourceSets.getByName("main").assets.setSrcDirs(emptyList<String>())
    compileSdk = 36

    // NDK r28c (28.2.13676358): 16 KB page-size support is the default (r27 introduced it), so
    // native LOAD segments are 16 KB-aligned and
    // ships a 16 KB-aligned libc++_shared.so — required for Android 15's 16 KB page
    // devices. The CMake link flag (CMakeLists.txt) pins the alignment explicitly too.
    ndkVersion = "28.2.13676358"

    defaultConfig {
        minSdk = 24
        testInstrumentationRunner = "com.argentroom.engine.EngineBoundaryInstrumentation"
        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++17"
                arguments += "-DANDROID_STL=c++_shared"
                // Vulkan compute route (GPU M1 #146; the default render and export
                // route since 294d3dc): compiled into every Android build, gated per
                // device by the on-device self-check with automatic CPU fallback and
                // no user toggle. The host parity-test builds stay stub (flag OFF in
                // CMake).
                arguments += "-DSPK_ENABLE_VULKAN=ON"
            }
        }
        ndk {
            abiFilters += ((project.findProperty("spk.abis") as String?)?.split(",")?.map { it.trim() } ?: listOf("arm64-v8a"))
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    // C++ sources test code lives under src/main/cpp/tests but is host-only
    // (standalone g++ host parity tests); it is not part of the Android library.

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

if (packSpectra.get()) androidComponents {
    onVariants { variant ->
        val taskName = "prepare" + variant.name.replaceFirstChar { it.uppercaseChar() } + "PackedSpectraAssets"
        val task = tasks.register<PreparePackedSpectraAssets>(taskName) {
            source.set(layout.projectDirectory.dir("src/main/assets"))
        }
        checkNotNull(variant.sources.assets).addGeneratedSourceDirectory(task, PreparePackedSpectraAssets::outputDirectory)
    }
}

kotlin {
    compilerOptions {
        jvmTarget = org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17
    }
}

dependencies {
    testImplementation(libs.junit)
}
