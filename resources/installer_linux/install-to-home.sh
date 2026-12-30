#!/usr/bin/env bash

set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONTENT="Surge Synth Team/MoniqueMonosynth"

die() {
    echo "ERROR: $*" >&2
    exit 1
}

warn() {
    echo
    echo "WARNING: $*"
}

if [[ $# -gt 0 ]]; then
    cat <<EOT
Usage: bash install-to-home.sh

Installs Monique and its manual into your home directory.
Do not run it with sudo.
EOT
    [[ $1 == "-h" || $1 == "--help" ]] && exit 0
    exit 1
fi

[[ ${EUID} -ne 0 ]] || die "run this as yourself, not as root or with sudo"
[[ ${HOME:-} == /* && -d ${HOME} ]] || die "HOME is not set to your home directory"

DATA_HOME="${HOME}/.local/share"
if [[ ${XDG_DATA_HOME:-} == /* ]]; then
    DATA_HOME="${XDG_DATA_HOME}"
fi

ITEMS=("MoniqueMonosynth.vst3" "MoniqueMonosynth.clap" "MoniqueMonosynth" "${CONTENT}/doc")
DESTS=(
    "${HOME}/.vst3/MoniqueMonosynth.vst3"
    "${HOME}/.clap/MoniqueMonosynth.clap"
    "${HOME}/.local/bin/MoniqueMonosynth"
    "${DATA_HOME}/${CONTENT}/doc"
)

for item in "${ITEMS[@]}"; do
    [[ -e "${SRC}/${item}" ]] || die "'${item}' is not beside this script. Unzip the whole archive and run it from there."
done

ARCH="$(uname -m)"
[[ -d "${SRC}/MoniqueMonosynth.vst3/Contents/${ARCH}-linux" ]] ||
    die "this download is not for your CPU (${ARCH}): it has $(ls "${SRC}/MoniqueMonosynth.vst3/Contents")"

TEMPS=()
cleanup() {
    [[ ${#TEMPS[@]} -eq 0 ]] || rm -rf "${TEMPS[@]}"
}
trap cleanup EXIT

# stage everything first, so a full disk leaves the old install alone
STAGED=()
for i in "${!ITEMS[@]}"; do
    dir="$(dirname "${DESTS[i]}")"
    mkdir -p "${dir}"
    tmp="$(mktemp -d "${dir}/.monique-install-XXXXXX")"
    TEMPS+=("${tmp}")
    cp -R "${SRC}/${ITEMS[i]}" "${tmp}/new"
    STAGED+=("${tmp}")
done

# some unzip tools drop the executable bit
chmod 0755 "${STAGED[2]}/new"

echo "Installing Monique to your home directory"
for i in "${!DESTS[@]}"; do
    dest="${DESTS[i]}"
    tmp="${STAGED[i]}"
    # rename, never overwrite: a running host may have the old one mapped
    if [[ -e ${dest} || -L ${dest} ]]; then
        mv "${dest}" "${tmp}/old"
    fi
    if ! mv "${tmp}/new" "${dest}"; then
        [[ ! -e "${tmp}/old" && ! -L "${tmp}/old" ]] || mv "${tmp}/old" "${dest}"
        die "could not install ${dest}"
    fi
    echo "  ${dest}"
done

if command -v ldd >/dev/null; then
    MISSING="$(
        for f in "${HOME}/.local/bin/MoniqueMonosynth" "${HOME}/.clap/MoniqueMonosynth.clap" \
            "${HOME}/.vst3/MoniqueMonosynth.vst3/Contents/${ARCH}-linux/MoniqueMonosynth.so"; do
            ldd "${f}" 2>&1 | sed -n '/not found/s/^[[:space:]]*//p' || true
        done | sort -u
    )"
    if [[ -n ${MISSING} ]]; then
        warn "Monique needs libraries your system does not have. Install them with your package manager:
${MISSING}"
    fi
fi

if [[ ":${PATH}:" != *":${HOME}/.local/bin:"* ]]; then
    warn "${HOME}/.local/bin is not on your PATH.
Start the standalone with its full path: ${HOME}/.local/bin/MoniqueMonosynth"
fi

echo
echo "Done. Rescan plugins in your DAW to pick up Monique."
