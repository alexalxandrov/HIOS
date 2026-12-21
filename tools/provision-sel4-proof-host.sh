#!/usr/bin/env bash
set -Eeuo pipefail

if [[ "${EUID}" -ne 0 ]]; then
  echo "Run as root: sudo bash tools/provision-sel4-proof-host.sh" >&2
  exit 1
fi

if [[ ! -r /etc/os-release ]]; then
  echo "Cannot identify the Linux distribution." >&2
  exit 1
fi
. /etc/os-release
case "${ID:-}" in
  ubuntu|debian) ;;
  *)
    echo "Unsupported distribution: ${ID:-unknown}. Use Ubuntu 24.04 LTS x86_64." >&2
    exit 1
    ;;
esac

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install --yes --no-install-recommends \
  build-essential cmake ninja-build git curl repo \
  python3 python3-dev python3-pip python3-venv \
  libxml2-utils ccache ncurses-dev librsvg2-bin \
  device-tree-compiler zlib1g-dev libarchive-dev \
  mlton haskell-stack \
  texlive-latex-base texlive-luatex texlive-fonts-recommended \
  texlive-latex-recommended texlive-latex-extra \
  texlive-metapost texlive-bibtex-extra texlive-plain-generic

for command_name in cmake ninja gcc ld stack lualatex kpsewhich repo python3 git curl; do
  command -v "$command_name"
done

stack --version
# Debian/Ubuntu's MLton does not support --version; query the installed package.
dpkg-query -W -f='MLton package: ${Version}\n' mlton-compiler
dpkg-query -W -f='TeX Live LaTeX base: ${Version}\n' texlive-latex-base
dpkg-query -W -f='TeX Live LuaTeX: ${Version}\n' texlive-luatex

ulem_path="$(kpsewhich ulem.sty)"
test -n "$ulem_path" && test -s "$ulem_path"
echo "TeX package ulem.sty: $ulem_path"

echo "Proof host dependencies installed successfully."
