#!/usr/bin/env bash

set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONTENT="Surge Synth Team/Monique"

usage() {
    cat <<EOT
Usage: bash install-to-home.sh [--uninstall] [--yes]

Installs Monique and its factory sounds, themes and manual into your home directory.
Do not run it with sudo.

  --uninstall   remove what this script installs; your own sounds are kept
  --yes         do not ask before replacing or removing factory content
EOT
}

die() {
    echo "ERROR: $*" >&2
    exit 1
}

warn() {
    echo
    echo "WARNING: $*"
}

UNINSTALL=0
YES=0
for arg in "$@"; do
    case "${arg}" in
    --uninstall) UNINSTALL=1 ;;
    -y | --yes) YES=1 ;;
    -h | --help)
        usage
        exit 0
        ;;
    *)
        usage >&2
        exit 1
        ;;
    esac
done

[[ ${EUID} -ne 0 ]] || die "run this as yourself, not as root or with sudo"
[[ ${HOME:-} == /* && -d ${HOME} ]] || die "HOME is not set to your home directory"

# the plugin ignores an empty or relative XDG_DATA_HOME too
DATA_HOME="${HOME}/.local/share"
if [[ ${XDG_DATA_HOME:-} == /* ]]; then
    DATA_HOME="${XDG_DATA_HOME}"
fi
FACTORY="${DATA_HOME}/${CONTENT}"

ITEMS=("MoniqueMonosynth.vst3" "MoniqueMonosynth.clap" "MoniqueMonosynth" "${CONTENT}/Patches" "${CONTENT}/Themes" "${CONTENT}/doc")
DESTS=(
    "${HOME}/.vst3/MoniqueMonosynth.vst3"
    "${HOME}/.clap/MoniqueMonosynth.clap"
    "${HOME}/.local/bin/MoniqueMonosynth"
    "${FACTORY}/Patches"
    "${FACTORY}/Themes"
    "${FACTORY}/doc"
)

# files in the installed factory folders which this zip would not put back
list_extras() {
    local kind
    for kind in Patches Themes; do
        [[ -d "${FACTORY}/${kind}" ]] || continue
        (cd "${FACTORY}" && find "${kind}/" -type f -print0) |
            while IFS= read -r -d '' f; do
                [[ -e "${SRC}/${CONTENT}/${f}" ]] || echo "  ${f}"
            done
    done
}

confirm_factory() {
    [[ -e "${FACTORY}/Patches" || -e "${FACTORY}/Themes" ]] || return 0
    [[ ${YES} -eq 0 ]] || return 0

    echo "This will $1 the factory Patches and Themes folders in"
    echo "  ${FACTORY}"
    echo "Anything you added or changed in them will be lost."
    echo "Sounds you saved in your Documents folder are not affected."

    if [[ -d "${SRC}/${CONTENT}" ]]; then
        local extras count
        extras="$(list_extras)"
        if [[ -n ${extras} ]]; then
            count="$(wc -l <<<"${extras}")"
            echo
            echo "$((count)) installed file(s) are not in this download, from an older version or added by you:"
            head -n 10 <<<"${extras}"
            [[ ${count} -le 10 ]] || echo "  ... and $((count - 10)) more"
        fi
    fi

    echo
    local answer=""
    read -r -p "Continue? [y/N] " answer || echo
    case "${answer}" in
    y | Y | yes | Yes | YES) ;;
    *) die "stopped; nothing was changed. Use --yes to skip this question." ;;
    esac
}

if [[ ${UNINSTALL} -eq 1 ]]; then
    confirm_factory remove
    for dest in "${DESTS[@]}"; do
        if [[ -e ${dest} || -L ${dest} ]]; then
            rm -rf "${dest}"
            echo "Removed ${dest}"
        fi
    done
    if [[ -d ${FACTORY} ]]; then
        if rmdir "${FACTORY}" 2>/dev/null; then
            rmdir "$(dirname "${FACTORY}")" 2>/dev/null || true
        else
            warn "${FACTORY} has other files in it, so it was kept."
        fi
    fi
    echo
    echo "Monique is uninstalled. Your own sounds and settings were not touched."
    exit 0
fi

for item in "${ITEMS[@]}"; do
    [[ -e "${SRC}/${item}" ]] || die "'${item}' is not beside this script. Unzip the whole archive and run it from there."
done

ARCH="$(uname -m)"
[[ -d "${SRC}/MoniqueMonosynth.vst3/Contents/${ARCH}-linux" ]] ||
    die "this download is not for your CPU (${ARCH}): it has $(ls "${SRC}/MoniqueMonosynth.vst3/Contents")"

confirm_factory replace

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

if [[ ${DATA_HOME} != "${HOME}/.local/share" ]]; then
    warn "the factory content followed XDG_DATA_HOME to ${DATA_HOME}.
A DAW started without that variable will not find it."
fi

if [[ -d "/usr/share/${CONTENT}" ]]; then
    warn "Monique is also installed system-wide in /usr/share, but the factory
content in ${FACTORY} is what it will use.
To go back to the system-wide one, run this script with --uninstall."
fi

echo
echo "Done. Rescan plugins in your DAW to pick up Monique."
