#!/bin/bash

#SETUP tools
if [[ ! -d "tools/" ]]; then
	# Alpine setup
	apk add musl-dev cmake make gcc g++ cppcheck sdl2-dev || true

	mkdir -p tools
	cd tools

	curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh

	./bin/arduino-cli core install esp32:esp32 --config-file ../.cli-config.yml

	cd ..
fi

#SETUP libraries
if [[ ! -d "libraries/" ]]; then
	mkdir -p libraries
	cd libraries

	#curl -L https://github.com/adafruit/Adafruit_CAN/archive/refs/tags/0.2.1.zip > ar.zip
	#unzip ar.zip
	#rm ar.zip

	cd ..
fi

#SETUP Clone git libraries
mkdir -p libraries
cd libraries

echo "Cloning git libraries..."

REPO_URL="https://github.com/Bodmer/TFT_eSPI.git"
DEST_DIR="$(basename "$REPO_URL" .git)"
echo "$REPO_URL"
if [ -d "$DEST_DIR" ]; then
	(cd "$DEST_DIR" && git pull)
else
	(git clone "$REPO_URL")
fi

REPO_URL="https://github.com/Bodmer/TFT_eWidget.git"
DEST_DIR="$(basename "$REPO_URL" .git)"
echo "$REPO_URL"
if [ -d "$DEST_DIR" ]; then
	(cd "$DEST_DIR" && git pull)
else
	(git clone "$REPO_URL")
fi

REPO_URL="https://github.com/furdog/eltek_valere_psu.git"
DEST_DIR="$(basename "$REPO_URL" .git)"
echo "$REPO_URL"
if [ -d "$DEST_DIR" ]; then
	(cd "$DEST_DIR" && git pull)
else
	(git clone "$REPO_URL")
fi

REPO_URL="https://github.com/furdog/charge_counter.git"
DEST_DIR="$(basename "$REPO_URL" .git)"
echo "$REPO_URL"
if [ -d "$DEST_DIR" ]; then
	(cd "$DEST_DIR" && git pull)
else
	(git clone -b "v0.3.2" "$REPO_URL")
fi

cd ..
