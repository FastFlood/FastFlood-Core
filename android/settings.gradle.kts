// FastHazard for Android: the web build of the application (wasm/app) in a WebView (android/README.md)
pluginManagement {
    repositories {
        google()
        // Google's mirror of Maven Central first: Maven Central limits the requests of busy addresses (the runners of
        // GitHub get "429 Too Many Requests")
        maven("https://maven-central.storage-download.googleapis.com/maven2/")
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        // Google's mirror of Maven Central first: Maven Central limits the requests of busy addresses (the runners of
        // GitHub get "429 Too Many Requests")
        maven("https://maven-central.storage-download.googleapis.com/maven2/")
        mavenCentral()
    }
}
rootProject.name = "FastHazard"
include(":app")
