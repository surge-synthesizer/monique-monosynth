#!/usr/bin/env bash

# usage: test_install_to_home.sh path/to/moniquemonosynth-Linux.zip

set -euo pipefail

ZIP="$1"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

unzip -q "${ZIP}" -d "${WORK}/un zipped"
SCRIPT="$(find "${WORK}/un zipped" -name install-to-home.sh)"
[[ -x ${SCRIPT} ]] || fail "no executable install-to-home.sh in the zip"
PRODUCTS="$(dirname "${SCRIPT}")"

same() {
    diff -r "$1" "$2" || fail "$2 does not match the zip"
}

check_installed() {
    same "${PRODUCTS}/MoniqueMonosynth.vst3" "${HOME}/.vst3/MoniqueMonosynth.vst3"
    same "${PRODUCTS}/MoniqueMonosynth.clap" "${HOME}/.clap/MoniqueMonosynth.clap"
    same "${PRODUCTS}/MoniqueMonosynth" "${HOME}/.local/bin/MoniqueMonosynth"
    same "${PRODUCTS}/Surge Synth Team/MoniqueMonosynth/doc" "$1/Surge Synth Team/MoniqueMonosynth/doc"
    [[ -x "${HOME}/.local/bin/MoniqueMonosynth" ]] || fail "standalone is not executable"
    [[ -z "$(find "${WORK}" -name '.monique-install-*')" ]] || fail "temporary files left behind"
}

new_home() {
    export HOME="${WORK}/homes/$1"
    mkdir -p "${HOME}"
}

unset XDG_DATA_HOME

echo "== default location, install, upgrade"
new_home "a user"
"${SCRIPT}"
check_installed "${HOME}/.local/share"
touch "${HOME}/.vst3/MoniqueMonosynth.vst3/stale"
"${SCRIPT}" >/dev/null
check_installed "${HOME}/.local/share"

echo "== XDG_DATA_HOME"
new_home xdg
export XDG_DATA_HOME="${HOME}/my data"
"${SCRIPT}" >/dev/null
check_installed "${XDG_DATA_HOME}"
[[ ! -e "${HOME}/.local/share" ]] || fail "XDG_DATA_HOME was ignored"
unset XDG_DATA_HOME

echo "== an incomplete zip changes nothing"
new_home incomplete
mv "${PRODUCTS}/Surge Synth Team" "${WORK}/aside"
if "${SCRIPT}"; then
    fail "installed an incomplete download"
fi
[[ ! -e "${HOME}/.vst3" ]] || fail "a failed install changed the home directory"

echo "PASS"
