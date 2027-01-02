export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)
Xvfb :9 -screen 0 1280x720x24 & export DISPLAY=:9; sleep 2
start() { stage "start $*"; args "$@"; adb shell am force-stop $PKG; adb logcat -c; adb shell am start -n $ACT >/dev/null; }
boot host-lvp -gpu host; sleep 20
D=/data/local/tmp/mealkit; adb shell mkdir -p $D/bin $D/samples $D/engine/tests $D/templates/empty/assets $D/tools/blender-addon/mealkit $D/build/check
adb push engine/tests/data $D/engine/tests | tail -1; adb push templates/empty/assets/ui $D/templates/empty/assets | tail -1; adb push tools/blender-addon/mealkit/schema.json $D/tools/blender-addon/mealkit | tail -1
adb shell mkdir -p $D/samples/coop; adb push $(ls -d samples/coop/* | grep -v "/art$\|/build$\|/export$") $D/samples/coop/ | tail -1
for e in coop_headless mealkit_tests; do adb push "$(find got -name $e | head -1)" $D/bin/ | tail -1; done; adb shell chmod 755 $D/bin/\*
stage tests; echo "LOG tests"; AT=400 adb shell "cd $D/bin && ./mealkit_tests; echo exit \$?" > ~/tests.txt 2>&1; grep -i "fail\|error" ~/tests.txt | head -30; tail -5 ~/tests.txt; echo ENDLOG
start; sleep 60; log title 30; pic title
bot() { n=$1; shift; (AT=900 adb shell "cd $D/bin && ./coop_headless --headless --bot --exit-tick 1000000 $*" > ~/host_$n.txt 2>&1) & }
hostlog() { echo "LOG host $1"; cut -c1-200 ~/host_$1.txt | tail -30; echo ENDLOG; }
leave() { stage "leave $1 s"; adb shell input keyevent KEYCODE_HOME; sleep $1; adb shell am start -n $ACT >/dev/null; stage back; }
# the phone as a client of two bots on the same device
bot a --seed 7 --host 27200 --players 3 --auto-start 3; sleep 4; bot b --join 127.0.0.1:27200; sleep 2
start --join 127.0.0.1:27200; sleep 90; pic match
leave 3; sleep 20; leave 15; sleep 30; pic after; log client 70; hostlog a; hostlog b
