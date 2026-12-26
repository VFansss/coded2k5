plugins {
    id("com.android.application")
}

val repoRoot: File = rootDir.parentFile
val hell2kJava: File = repoRoot.resolve("src/third_party/hell2k/android/app/src/main/java")
val gameVersion: String = providers.fileContents(layout.projectDirectory.file("../../VERSION")).asText.get().trim()
val gameVersionCode: Int = run {
    val m = Regex("""^(\d+)\.(\d+)\.(\d+)(?:-.*)?$""").matchEntire(gameVersion) ?: error("Invalid VERSION: '$gameVersion'")
    m.groupValues[1].toInt() * 10000 + m.groupValues[2].toInt() * 100 + m.groupValues[3].toInt()
}

fun signingValue(name: String): String? =
    (findProperty(name) as String?) ?: System.getenv(name.uppercase().replace('.', '_'))

val releaseKeystore = signingValue("coded2k5.android.keystore.path")
val bundleAssetsDir: String? =
    (findProperty("coded2k5.bundleAssetsDir") as String?)?.takeIf { it.isNotBlank() }
val hasBundledDiscs: Boolean =
    bundleAssetsDir != null && file(bundleAssetsDir).isDirectory

android {
    namespace = "org.coded2k5.app"
    compileSdk = 37
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "org.coded2k5.app"
        minSdk = 29
        targetSdk = 37
        versionCode = maxOf(gameVersionCode, 1)
        versionName = gameVersion
        buildConfigField("boolean", "HAS_BUNDLED_DISCS", hasBundledDiscs.toString())

        ndk {
            abiFilters += (findProperty("coded2k5.abis") as String? ?: "arm64-v8a").split(",").map { it.trim() }
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DCODED2K5_BUILD_TESTS=OFF", "-DANDROID_STL=c++_static")
                val sdl = repoRoot.resolve("build/native/_deps/sdl3-src")
                if (sdl.resolve("CMakeLists.txt").isFile) {
                    arguments += "-DFETCHCONTENT_SOURCE_DIR_SDL3=${sdl.invariantSeparatorsPath}"
                }
                cFlags += listOf("-O3", "-DNDEBUG")
                cppFlags += listOf("-O3", "-DNDEBUG")
                targets += "coded2k5"
            }
        }
    }

    buildFeatures {
        buildConfig = true
    }

    signingConfigs {
        if (releaseKeystore != null) {
            create("release") {
                storeFile = file(releaseKeystore)
                storePassword = signingValue("coded2k5.android.keystore.password")
                keyAlias = signingValue("coded2k5.android.key.alias")
                keyPassword = signingValue("coded2k5.android.key.password")
            }
        }
    }

    buildTypes {
        getByName("debug") {
            applicationIdSuffix = ".debug"
            versionNameSuffix = "-debug"
        }
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release")
        }
    }

    externalNativeBuild {
        cmake {
            path = repoRoot.resolve("CMakeLists.txt")
            version = "4.1.2"
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }

    androidResources {
        // Avoid re-compressing large already-compressed disc archives/videos in private bundled builds.
        noCompress += listOf("arc", "pmf", "bin", "at3", "wav", "ogg", "pak", "utx", "ukx", "usx", "u", "uax", "unr", "iso")
    }

    if (hasBundledDiscs) {
        sourceSets.getByName("main").assets.directories.add(file(bundleAssetsDir!!).absolutePath)
    }

    lint {
        disable += listOf("GradleDependency", "OldTargetApi", "NewerVersionAvailable")
    }
}

abstract class CollectFiles : DefaultTask() {
    @get:InputFiles
    @get:PathSensitive(PathSensitivity.RELATIVE)
    abstract val from: ConfigurableFileCollection

    @get:Internal
    abstract val base: DirectoryProperty

    @get:OutputDirectory
    abstract val into: DirectoryProperty

    @TaskAction
    fun copy() {
        val out = into.get().asFile
        out.deleteRecursively()
        from.files.forEach { it.copyTo(out.resolve(it.relativeTo(base.get().asFile).invariantSeparatorsPath)) }
    }
}

val sharedJava = tasks.register<CollectFiles>("collectSharedJava") {
    base.set(hell2kJava)
    from.from(fileTree(hell2kJava) {
        include("org/libsdl/app/**", "org/hell2k/app/IsoExtractor.java", "org/hell2k/app/WssClient.java",
                "org/hell2k/app/MemoryCardActivity.java", "org/hell2k/app/MemoryCardEngine.java", "org/hell2k/app/MemoryCardView.java",
                "org/hell2k/app/SavePaths.java")
    })
}
val configuration = tasks.register<CollectFiles>("collectConfiguration") {
    base.set(repoRoot.resolve("config"))
    from.from(repoRoot.resolve("config/controls.json"), repoRoot.resolve("config/web-portal.json"))
}
val licenses = tasks.register<CollectFiles>("collectLicenses") {
    base.set(repoRoot)
    from.from(listOf("LICENSE", "THIRD_PARTY_LICENSES.md", "src/third_party/hell2k/THIRD_PARTY_LICENSES.md").map { repoRoot.resolve(it) })
}

androidComponents {
    onVariants { variant ->
        variant.sources.java?.addGeneratedSourceDirectory(sharedJava, CollectFiles::into)
        variant.sources.assets?.addGeneratedSourceDirectory(licenses, CollectFiles::into)
        variant.sources.assets?.addGeneratedSourceDirectory(configuration, CollectFiles::into)
    }
}
