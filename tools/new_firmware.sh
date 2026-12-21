#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# A new firmware from fm1-base's template: firmwares/NAME, its own identity (the next free FM-1_7N), version 0.1.
# Then: its line in PROJECTS.md, tools/run_tests.sh NAME, and a push puts it on the site.
# The display name is NAME in capitals: the package is NAME-X.Y.Z.fwsc (tools/plan.py checks they agree).
#   tools/new_firmware.sh NAME
set -eu
cd "$(dirname "$0")/.."
name=${1:?usage: tools/new_firmware.sh NAME}
disp=$(echo "$name" | tr a-z A-Z)
case "$name" in *[!a-z0-9]*|"") echo "NAME: lower-case letters and digits"; exit 2;; esac
[ ! -e "firmwares/$name" ] || { echo "firmwares/$name exists"; exit 2; }
n=73
while grep -qs "^id_prefix = \"FM-1_$n\"" firmwares/*/fm1.toml; do n=$((n + 1)); done
cp -r base/template "firmwares/$name"
rm -rf "firmwares/$name/.github"
echo "0.1" > "firmwares/$name/VERSION"
sed -i.bak -e "s/^name = .*/name = \"$disp\"/" -e "s/^id_prefix = .*/id_prefix = \"FM-1_$n\"/" \
    -e "s/^usb_product = .*/usb_product = \"$disp FM-1\"/" -e "s/^usb_manufacturer = .*/usb_manufacturer = \"Simon\"/" \
    "firmwares/$name/fm1.toml" && rm "firmwares/$name/fm1.toml.bak"
sed -i.bak "s/^#define APP_NAME .*/#define APP_NAME \"$disp\"/" "firmwares/$name/app.h" && rm "firmwares/$name/app.h.bak"
echo "firmwares/$name: identity FM-1_$n. Next: the site's keys in fm1.toml (tagline, description, repo, install,"
echo "screenshot), a line in PROJECTS.md, tools/run_tests.sh $name."
