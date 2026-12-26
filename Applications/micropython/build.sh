# build.sh FOLDER: compiles into FOLDER, a new one, and makes FOLDER/python
cd "$(dirname "$0")/ports/fuzix" || exit 1
R=$(cd ../../../.. && pwd)
mkdir -p "$1" && make -s R=$R BUILD="$1" -j$(nproc) || exit 1
