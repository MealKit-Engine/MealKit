#!/bin/bash
# Temporary: starts the exported co-op sample in an Android emulator and prints logs and pictures
adb() { timeout ${AT:-60} $ANDROID_HOME/platform-tools/adb "$@"; }
stage() { echo "STAGE $(date +%T) $*"; }
export ANDROID_AVD_HOME=$HOME/avd; mkdir -p $ANDROID_AVD_HOME
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules >/dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
T=$(ls -d $ANDROID_HOME/cmdline-tools/*/bin | tail -1); export PATH=$T:$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH
IMG="system-images;android-34;google_apis;x86_64"
stage image
yes | timeout 400 sdkmanager --install emulator "$IMG" 2>&1 | tail -2
(sudo apt-get update -q; sudo apt-get install -y -q imagemagick mesa-vulkan-drivers libvulkan1 vulkan-tools xvfb libgl1-mesa-dri libegl1) >/dev/null 2>&1
echo no | timeout 60 avdmanager create avd -n t -k "$IMG" -d pixel_6 --force | tail -1
echo "OUT icds: $(ls $ANDROID_HOME/emulator/lib64/vulkan | tr '\n' ' ') system: $(ls /usr/share/vulkan/icd.d | tr '\n' ' ')"; emulator -help-gpu 2>&1 | head -30 | sed 's/^/OUT /'
PKG=com.mealkit.coop; ACT=$PKG/com.mealkit.MealKitActivity
pic() { adb exec-out screencap -p > $1.png; convert $1.png -resize 900x -quality 60 $1.jpg && { echo "PIC $1"; base64 -w 0 $1.jpg; echo; echo "ENDPIC"; }; }
args() { printf '%s\n' "$@" > args.txt; adb shell mkdir -p /sdcard/Android/data/$PKG/files; adb push args.txt /sdcard/Android/data/$PKG/files/args.txt | tail -1; }
log() { echo "LOG $1"; adb logcat -d -v time | grep -E "MealKit|AndroidRuntime|F DEBUG|F/DEBUG|F/libc|[Vv]ulkan" | grep -v "nativeloader" | cut -c1-260 | tail -${2:-60}; echo ENDLOG; }
boot() { # name, options for the emulator
    local name=$1; shift; stage "boot $name"
    emulator -avd t -no-window -no-audio -no-boot-anim -no-snapshot -memory 6144 -cores 4 "$@" > emu.log 2>&1 &
    AT=200 adb wait-for-device; for i in $(seq 90); do [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 2; done
    grep -i "vulkan\|gpu\|error\|render" emu.log | head -12 | sed 's/^/OUT /'
    AT=300 adb install -r "$(find . -name coop.apk | head -1)" | tail -1; stage installed
}
off() { adb emu kill; sleep 5; pkill -9 qemu; sleep 3; }
source .github/android_steps.sh
