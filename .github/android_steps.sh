export VK_ICD_FILENAMES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | head -1)
Xvfb :9 -screen 0 1280x720x24 & export DISPLAY=:9; sleep 2
start() { stage "start $*"; args "$@"; adb shell am force-stop $PKG; adb logcat -c; adb shell am start -n $ACT >/dev/null; }
boot host-lvp -gpu host; sleep 20
start --debug-ui; sleep 75; log title 30; pic title
adb shell input tap 1100 1030; sleep 6; pic bar
H=$(find . -name coop_headless | head -1); chmod +x $H; H=$(realpath $H)
host() { (cd samples/coop; timeout 420 $H --headless --bot --seed 7 --exit-tick 1000000 "$@" > ~/host_$N.txt 2>&1) & }
hostlog() { echo "LOG host $N"; cut -c1-200 ~/host_$N.txt | grep -v "perf" | tail -30; echo ENDLOG; }
leave() { stage "leave $1 s"; adb shell input keyevent KEYCODE_HOME; sleep $1; adb shell am start -n $ACT >/dev/null; stage back; }
# the phone as a client of two bots
N=1; host --host 27200 --local --players 3 --auto-start 3
(N=b; cd samples/coop; timeout 420 $H --headless --bot --exit-tick 1000000 --join 127.0.0.1:27200 > ~/host_b.txt 2>&1) &
sleep 2; start --join 10.0.2.2:27200; sleep 80; pic match
leave 3; sleep 15; leave 15; sleep 20; pic after; log client 60; hostlog
