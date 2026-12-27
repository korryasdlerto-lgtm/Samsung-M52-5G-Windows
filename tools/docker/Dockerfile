# M52 Windows port (2026-11-22): build environment for mu_aloha_platforms, after its own Dockerfile (without the mirrors.ustc.edu.cn switch).
# Ubuntu 24.04 (Python 3.12: edk2-pytool-library 0.22.3 needs > 3.10, so not 22.04) with clang 14 for the build (CLANG_BIN):
# clang 18 stops on implicit function declarations in QcomModulePkg/Library/LibUfdt (AllocatePool / FreePool / strtoul).
# The source tree is mounted at /build, nothing is copied into the image.
# setuptools<81: edk2-pytool-extensions 0.28.0 imports pkg_resources (not in a Python 3.12 venv, removed in setuptools 81);
# uefi_firmware: parser for the UEFI volumes of the phone's xbl.elf.
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -y && apt-get -y install --no-install-recommends \
        uuid-dev clang llvm clang-14 llvm-14 lld-14 gcc-aarch64-linux-gnu lld python3 python3-venv python3-pip python3-git \
        git git-core build-essential iasl nasm gettext locales gnupg ca-certificates curl mono-devel \
    && rm -rf /var/lib/apt/lists/* && locale-gen en_US.UTF-8
# nuget.exe under mono, as build_setup.sh of mu_aloha_platforms does
RUN curl -fsSL -o /usr/local/lib/nuget.exe https://dist.nuget.org/win-x86-commandline/latest/nuget.exe \
    && printf '#!/bin/sh\nexec mono /usr/local/lib/nuget.exe "$@"\n' > /usr/local/bin/nuget && chmod 755 /usr/local/bin/nuget
ENV LANG=en_US.utf8
ENV CLANG_BIN=/usr/lib/llvm-14/bin/
# CLANG_BIN, not CLANGPDB_BIN of the README: MU_BASECORE/BaseTools/Conf/tools_def.template 1935-1937 use ENV(CLANG_BIN)
COPY pip-requirements.txt /tmp/pip-requirements.txt
RUN python3 -m venv /venv && /venv/bin/pip install --no-cache-dir --upgrade -r /tmp/pip-requirements.txt \
    && /venv/bin/pip install --no-cache-dir "setuptools<81" uefi_firmware \
    && git config --system --add safe.directory '*'
ENV PATH=/venv/bin:$PATH
WORKDIR /build
CMD ["/bin/bash"]
