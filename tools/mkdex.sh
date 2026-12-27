#!/bin/sh
# Compiles app/java/BackupJob.java into app/java/classes.dex (kept in the repository, so building the app needs no
# Java). Run it after changing the .java file. Ubuntu packages: default-jdk-headless dalvik-exchange libandroid-23-java
set -e
cd "$(dirname "$0")/.."
JAR=${ANDROID_JAR:-/usr/lib/android-sdk/platforms/android-23/android.jar}
rm -rf build/java && mkdir -p build/java
javac -Xlint:-options -source 8 -target 8 -bootclasspath "$JAR" -d build/java app/java/BackupJob.java
dalvik-exchange --dex --min-sdk-version=26 --output=app/java/classes.dex build/java
sha256sum app/java/BackupJob.java | cut -c 1-64 > app/java/classes.dex.source     # the test gate checks that the two belong together
ls -l app/java/classes.dex
