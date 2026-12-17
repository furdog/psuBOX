mkdir -p build
cd build
cmake -G "Unix Makefiles" ..
make
timeout 10s ./MyFirmware || ( [[ $? -eq 124 ]] && echo "Done ok!" )
rm MyFirmware
