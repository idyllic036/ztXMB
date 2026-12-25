#!/usr/bin/env bash
# shellcheck disable=SC2034
iso_name="ztXMB"
iso_label="ZTXMB"
iso_publisher="ztXMB"
iso_application="ztXMB"
iso_version="${ZTXMB_VERSION:?}"
install_dir="ztxmb"
bootmodes=('bios.syslinux' 'uefi.systemd-boot')
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
airootfs_image_tool_options=('-comp' 'xz' '-Xbcj' 'x86' '-b' '1M' '-Xdict-size' '1M')
file_permissions=(
  ["/etc/shadow"]="0:0:400"
  ["/etc/sudoers.d"]="0:0:750"
  ["/etc/sudoers.d/10-live"]="0:0:440"
  ["/root"]="0:0:750"
  ["/usr/local/bin/ztxmb-install"]="0:0:755"
  ["/usr/local/bin/ztxmb-gpu"]="0:0:755"
)
