# Sourced by build.sh and build4.sh, with X set to the compiler's prefix. Gets
# NickelHook and QuickJS, checks them against the digests below, and unpacks
# them fresh for each build. The archives are kept in .downloads and checked
# again every time; copies put there by hand work for building offline.
deps=$(mktemp -d)
trap 'rm -rf "$deps"' EXIT

verified() { # name url sha256
  mkdir -p .downloads
  [ -f ".downloads/$1" ] || { curl -fsSL "$2" -o ".downloads/$1.part" && mv ".downloads/$1.part" ".downloads/$1"; }
  cp ".downloads/$1" "$deps/$1"
  echo "$3  $deps/$1" | sha256sum -c --quiet || { echo ".downloads/$1 is not the expected file: delete it to download it again"; exit 1; }
}

verified nickelhook.tar.gz \
  https://github.com/nicoverbruggen/NickelHook/archive/0611c65bdd17f1dfee5ac91b30e3fe4dd7dcc625.tar.gz \
  810763a5573d72e1780591c945e8f43c8bed96e292f6965d9598b46c4bb045a1
export NICKELHOOK="$deps/NickelHook/"
mkdir "$NICKELHOOK"
tar xzf "$deps/nickelhook.tar.gz" -C "$NICKELHOOK" --strip-components=1

# Runs the JavaScript widgets.
verified quickjs-0.18.0.zip \
  https://github.com/quickjs-ng/quickjs/releases/download/v0.18.0/quickjs-amalgam.zip \
  6c05066a6b62b483e2ba0f83d7a16688c6958182b214bfd693529434cef84a9e
export QUICKJS="$deps/quickjs"
unzip -oq "$deps/quickjs-0.18.0.zip" -d "$QUICKJS"
# fmod got a new version in glibc 2.38; ask for the one every Kobo has.
echo '__asm__(".symver fmod,fmod@GLIBC_2.4");' > "$QUICKJS/old-glibc.h"
"${X}gcc" -include "$QUICKJS/old-glibc.h" -std=gnu11 -D_GNU_SOURCE -O2 -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=hard -mthumb \
  -fPIC -fvisibility=hidden -c "$QUICKJS/quickjs-amalgam.c" -o "$QUICKJS/quickjs.o"
