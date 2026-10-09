#!/bin/bash
#处理参数，规范化参数
ARGS=`getopt -a -o p:b:h:: --long product:,build::,options::,help::,ninja -- "$@"`
#echo $ARGS
#将规范化后的命令行参数分配至位置参数（$1,$2,...)
eval set -- "${ARGS}"
TOPDIR=$(dirname "$(readlink -f "$0")")
declare -A TOOLCHAINS #key/value dict ,key is platform,value is toolchain,key must be uppercase

if [ -n "$VCPKG_ROOT" ]; then
    VCPKGROOT="$VCPKG_ROOT"
elif [ -n "$VCPKGROOT" ]; then
    VCPKGROOT="$VCPKGROOT"
elif [ -d "$HOME/vcpkg" ]; then
    VCPKGROOT="$HOME/vcpkg"
elif [ -d "/opt/vcpkg" ]; then
    VCPKGROOT=/opt/vcpkg
fi

if [ ! -f "$VCPKGROOT/vcpkg" ] && [ ! -f "$VCPKGROOT/vcpkg.exe" ] && [ ! -f "$VCPKGROOT/vcpkg.bat" ]; then
    echo "vcpkg not found"
    exit 1
elif [ ! -f "$VCPKGROOT/cdroid_install_libs.sh" ]; then
    tar -zxvf scripts/cdroidpatch4vcpkg.tar.gz -C "$VCPKGROOT"
    echo "VCPKG has patched cdroid"
    echo "cheking x64 triplet deps libraries"
    if [ ! -d "$VCPKGROOT/installed/x64-linux-dynamic/lib" ];then
       echo "now we need to install cdroid deps for x64 triplet,pls wait some minutes... "
       pushd "$VCPKGROOT"
       ./cdroid_install_libs.sh --triplet=x64-linux-dynamic
       popd
    fi
fi

TOOLCHAINS["SIGMA"]=${VCPKGROOT}/scripts/toolchains/ssd202-mtitoolchain.cmake
TOOLCHAINS["ALI3528"]=${VCPKGROOT}/scripts/toolchains/ali3528-mtitoolchain.cmake
TOOLCHAINS["R818"]=${VCPKGROOT}/scripts/toolchains/r818-toolchain.cmake
TOOLCHAINS["D211"]=${VCPKGROOT}/scripts/toolchains/artinchip-d211-toolchain.cmake
TOOLCHAINS["HI3536"]=${VCPKGROOT}/scripts/toolchains/hisi3536-toolchain.cmake
TOOLCHAINS["INGENIC"]=${VCPKGROOT}/scripts/toolchains/ingenic-x2600-toolchain.cmake
TOOLCHAINS["AD102"]=${VCPKGROOT}/scripts/toolchains/ingenic-ad102-toolchain.cmake
TOOLCHAINS["TINAT113"]=${VCPKGROOT}/scripts/toolchains/tinat113-toolchain.cmake
TOOLCHAINS["RK3506"]=${VCPKGROOT}/scripts/toolchains/rk3506-toolchain.cmake
TOOLCHAINS["SSD2351"]=${VCPKGROOT}/scripts/toolchains/ssd2351-toolchain.cmake
TOOLCHAINS["RK1126"]=${VCPKGROOT}/scripts/toolchains/rk1126-toolchain.cmake
TOOLCHAINS["ANDROID"]=${VCPKGROOT}/scripts/buildsystems/vcpkg.cmake
# x86_64 flavor of the Android product (emulator-friendly); options come from
# androidx64.txt (x86_64 ABI + x64-android triplet), arm64 stays in android.txt.
TOOLCHAINS["ANDROIDX64"]=${VCPKGROOT}/scripts/buildsystems/vcpkg.cmake
declare -A DEPLIBS #key/value dict,key is platform,value is deplibs dir in vcpkg,key must be uppercase

DEPLIBS["X64"]=${VCPKGROOT}/installed/x64-linux-dynamic
DEPLIBS["SIGMA"]=${VCPKGROOT}/installed/sigma-linux-dynamic
DEPLIBS["R818"]=${VCPKGROOT}/installed/r818-linux
DEPLIBS["D211"]=${VCPKGROOT}/installed/artinchip-d211-linux-dynamic
DEPLIBS["HI3536"]=${VCPKGROOT}/installed/hisi3536-linux
DEPLIBS["INGENIC"]=${VCPKGROOT}/installed/ingenic-linux
DEPLIBS["AD102"]=${VCPKGROOT}/installed/ingenic-ad102-linux
DEPLIBS["TINAT113"]=${VCPKGROOT}/installed/tinat113-linux-dynamic
DEPLIBS["RK3506"]=${VCPKGROOT}/installed/rk3506-linux-dynamic
DEPLIBS["SSD2351"]=${VCPKGROOT}/installed/ssd2351-linux-dynamic
DEPLIBS["RK1126"]=${VCPKGROOT}/installed/rk1126-linux-dynamic
DEPLIBS["WIN32"]=${VCPKGROOT}/installed/x64-windows:${VCPKGROOT}/installed/x64-windows-release
DEPLIBS["ANDROID"]=${VCPKGROOT}/installed/arm64-android
DEPLIBS["ANDROIDX64"]=${VCPKGROOT}/installed/x64-android

OSNAME=""
if [ "$(uname)" = "Linux" ]; then
    OSNAME="x64"
elif [ -d "/c" ]; then
    OSNAME="win32"
fi
CDROID_VALID_PORTS="${OSNAME}"
SHOWHELP=0
PRODUCT="${OSNAME}"
BUILD_TYPE="Release"
BUILDWITHNINJA=""

for key in "${!TOOLCHAINS[@]}"
do
  CDROID_VALID_PORTS="${CDROID_VALID_PORTS},$key"
done

while :
do
   case $1 in
        -p|--product)
                PRODUCT=$2
                echo "product=$PRODUCT"
                shift
                ;;
        -b|--build)
                BUILD_TYPE=$2
                echo "build=$BUILD_TYPE"
                shift
                ;;
        -h|--help)
                SHOWHELP=1
                echo "showhelp"
                shift
                ;;
        --ninja)
                BUILDWITHNINJA="-G Ninja"
                echo "build with ninja"
                shift
                ;;
        --options)
                OPTIONS_FILE="../$2"
                ;;
        --)
                shift
                break
                ;;
        *)
                break
                ;;
   esac
   shift
done

PORT=${PORT^^}
PRODUCT=${PRODUCT^^}
BUILD_TYPE=${BUILD_TYPE,,}
BUILD_TYPE=${BUILD_TYPE^}
OPTIONS_FILE="../${PRODUCT,,}.txt"
CDROID_DIR=${TOPDIR}/out${PRODUCT}-${BUILD_TYPE}
echo "VALID_PORTS=${CDROID_VALID_PORTS}"
echo "product=$PRODUCT ${PRODUCT,,}"
echo "build=${BUILD_TYPE}/${BUILD_TYPE,,}"

if [ "$PRODUCT" = "X64" ] || [ "$PRODUCT" = "WIN32" ]; then
    echo "x64"
    TOOLCHAIN_FILE=""
elif [ "$PRODUCT" != "X64" ] && [ "$PRODUCT" != "WIN32" ]; then
    TOOLCHAIN_FILE=${TOOLCHAINS[${PRODUCT}]}
    if [ "$TOOLCHAIN_FILE" = "" ]; then
       SHOWHELP=1
    fi
fi

OUTDIR=out${PRODUCT}-${BUILD_TYPE}
DEPLIBS_DIR=${DEPLIBS[$PRODUCT]}


#Debug version'sDEPLIB seems has some trouble in some platform(r818)
#Colon-join is only valid for the PATH/PKG_CONFIG exports below (environment
#semantics). CMAKE_PREFIX_PATH is a CMake LIST whose separator is a SEMICOLON —
#a colon-joined string is taken as one nonexistent path and silently disables
#the whole vcpkg tree resolution on fresh configures (cached old trees keep
#working off stale found-paths, which is why this survived so long: it shows
#up as -lXXX-NOTFOUND link errors on clean checkouts).
if [ "${BUILD_TYPE,,}" = "debug" ]; then
   CMAKE_DEPLIBS_DIR="${DEPLIBS_DIR}/debug;${DEPLIBS_DIR}"
   DEPLIBS_DIR="${DEPLIBS_DIR}/debug:${DEPLIBS_DIR}"
else
   CMAKE_DEPLIBS_DIR="${DEPLIBS_DIR}"
fi

echo "DEPLIBS_DIR=${DEPLIBS_DIR} product=$PRODUCT"
echo "TOOLCHAIN_FILE=${TOOLCHAIN_FILE} SHOWHELP=${SHOWHELP}"
echo "========DEPLIBS_DIR=${DEPLIBS_DIR} BUILDTYPE=${BUILD_TYPE}"
export PATH=$DEPLIBS_DIR:$PATH

if [ $SHOWHELP -gt 0 ] ;then
    echo "Usage: $0 [options] $#"
    echo "-P|--product [${CDROID_VALID_PORTS}] default is x64"
    echo "-b|--build[Debug,Release,RelWithDebInfo,MinSizeRel]"
    echo "-h|--help Show Help Info,Usage"
    echo ""
    exit
fi

mkdir -p ${OUTDIR}
pushd ${OUTDIR}

export PKG_CONFIG_PATH=$DEPLIBS_DIR/lib/pkgconfig
export PKG_CONFIG_LIBDIR=$DEPLIBS_DIR/lib/pkgconfig
echo PKG_CONFIG_PATH=${PKG_CONFIG_PATH}

# NDK location for the android products: android{,x64}.txt consume it via
# envsubst ($ANDROID_NDK). Sessions started before the sdkmanager-managed
# install may carry a stale/empty value, so default to the SDK's copy —
# the same layout build_android_apk.sh falls back to for ANDROID_SDK_ROOT.
# (No ${VAR:-default} inside the .txt: GNU envsubst does not expand it.)
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$HOME/Android/Sdk/ndk/27.2.12479018}

# Create cmake -D options
CMAKE_SWITCHES=""
echo "OPTIONS_FILE=$OPTIONS_FILE"
if [ -f "$OPTIONS_FILE" ]; then
    echo "Fetch options from '$OPTIONS_FILE' "
    while IFS= read -r line; do
        if [[ -n "$line" && ! "$line" =~ ^# ]]; then
            key="${line%%=*}"
            value="${line#*=}"
            expanded_value=$(echo "$value" | envsubst)
            CMAKE_SWITCHES+=" -D${key}=${expanded_value}"
            echo ${key}=${expanded_value}
        fi
    done < "$OPTIONS_FILE"
    echo "$CMAKE_SWITCHES"
fi

cmake ${BUILDWITHNINJA} \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5  \
    -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE} \
    -DCMAKE_INSTALL_PREFIX=./ \
    -DCMAKE_PREFIX_PATH=${CMAKE_DEPLIBS_DIR} \
    -DCMAKE_MODULE_PATH=${CMAKE_DEPLIBS_DIR} \
    -DCDROID_CHIPSET=${PRODUCT,,} \
    -DCMAKE_BUILD_TYPE=${BUILD_TYPE} \
    ${CMAKE_SWITCHES} \
        ..

# Host/desktop builds: snapshot the build machine's fontconfig into an
# Android-format fonts.xml at the out root. The runtime prefers it over
# enumerating every installed font (product devices keep their own
# /system/etc/fonts.xml). Cross builds skip this — the target device
# supplies its own fonts.xml.
if command -v fc-match >/dev/null 2>&1; then
    bash ${TOPDIR}/scripts/genfontsxml.sh "${TOPDIR}/${OUTDIR}/fonts.xml"
fi

popd
