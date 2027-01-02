#!/bin/bash
# Temporary: starts the exported co-op sample in an Android emulator and prints logs and pictures
adb() { timeout ${AT:-60} $ANDROID_HOME/platform-tools/adb "$@"; }
stage() { echo "STAGE $(date +%T) $*"; }
export ANDROID_AVD_HOME=$HOME/avd; mkdir -p $ANDROID_AVD_HOME
stage kvm
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules >/dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
T=$(ls -d $ANDROID_HOME/cmdline-tools/*/bin | tail -1); export PATH=$T:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH
IMG="system-images;android-34;google_apis;x86_64"
stage image
yes | timeout 400 sdkmanager --install emulator "$IMG" 2>&1 | tail -2
stage avd
echo no | timeout 60 avdmanager create avd -n t -k "$IMG" -d pixel_6 --force | tail -1
emulator -avd t -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -memory 6144 -cores 4 > emu.log 2>&1 &
stage boot; AT=300 adb wait-for-device; stage device; for i in $(seq 150); do [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 2; done
echo "ABI $(adb shell getprop ro.product.cpu.abilist)"; tail -3 emu.log
stage booted $(adb shell getprop sys.boot_completed); tail -20 emu.log
APK=$(find . -name "coop.apk" | head -1); ls -la $APK; AT=300 adb install -r "$APK"; stage installed
PKG=com.mealkit.coop; ACT=$PKG/com.mealkit.MealKitActivity
pic() { adb exec-out screencap -p > $1.png; convert $1.png -resize 900x -quality 60 $1.jpg; echo "PIC $1"; base64 -w 0 $1.jpg; echo; echo "ENDPIC"; }
args() { printf '%s\n' "$@" > args.txt; adb shell mkdir -p /sdcard/Android/data/$PKG/files; adb push args.txt /sdcard/Android/data/$PKG/files/args.txt | tail -1; }
log() { echo "LOG $1"; adb logcat -d -v time | grep -E "MealKit|AndroidRuntime|F DEBUG|F/DEBUG|F/libc|[Vv]ulkan|ActivityTaskManager.*coop" | grep -v "nativeloader" | cut -c1-260 | tail -${2:-60}; echo ENDLOG; }
which convert || sudo apt-get install -y -q imagemagick >/dev/null
if [ "$(adb shell getprop sys.boot_completed | tr -d "\r")" = 1 ]; then source .github/android_steps.sh; fi
adb emu kill; sleep 3
