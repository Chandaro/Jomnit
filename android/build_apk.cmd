@echo off
rem Builds the debug APK with the tools in D:\AndroidBuild (JDK 17, Android SDK, Gradle 8.11.1).
set JAVA_HOME=D:\AndroidBuild\jdk\jdk-17.0.21.1+2
set ANDROID_HOME=D:\AndroidBuild\sdk
set GRADLE_USER_HOME=D:\AndroidBuild\gradle-home
set PATH=%JAVA_HOME%\bin;%PATH%
cd /d %~dp0
call D:\AndroidBuild\gradle-8.11.1\bin\gradle.bat --no-daemon assembleDebug %*
