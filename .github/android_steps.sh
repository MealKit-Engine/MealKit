try() {
  adb logcat -c; adb shell am start -n $ACT >/dev/null; sleep 20
  adb logcat -d | grep -E "GPU:|lacks|Renderer" | sed 's/^/OUT /'
}
export ANDROID_EMU_VK_ICD=lavapipe; boot lavapipe-env -gpu swiftshader_indirect; try; off
unset ANDROID_EMU_VK_ICD
export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1) LIBGL_ALWAYS_SOFTWARE=1
xvfb-run -a true; Xvfb :9 -screen 0 1280x720x24 & export DISPLAY=:9; sleep 2
boot host-lvp -gpu host; try; args --debug-ui; adb shell am force-stop $PKG; adb logcat -c; adb shell am start -n $ACT; sleep 60; log first; pic title; off
