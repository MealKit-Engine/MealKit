boot swift -gpu swiftshader_indirect; sleep 15
B=$(dirname $(find got -name mealkit_tests | head -1)); mkdir -p build/linux/AndroidHeadless/bin; cp $B/* build/linux/AndroidHeadless/bin/
echo "LOG tests"; pwsh tools/android_test.ps1 -AnySamples; echo ENDLOG
