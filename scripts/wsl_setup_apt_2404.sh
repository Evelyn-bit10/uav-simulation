#!/bin/bash
# 把 Ubuntu 24.04 (noble) 的 apt 源换成清华镜像。
# 用法： wsl -d Ubuntu-24.04 -u root -e bash /mnt/d/UAV_simulation/scripts/wsl_setup_apt_2404.sh
set -e

STAMP=$(date +%Y%m%d_%H%M%S)

# 24.04 默认用 deb822 格式（ubuntu.sources），先备份
if [ -f /etc/apt/sources.list.d/ubuntu.sources ]; then
    cp /etc/apt/sources.list.d/ubuntu.sources "/etc/apt/sources.list.d/ubuntu.sources.bak.${STAMP}"
fi

cat > /etc/apt/sources.list.d/ubuntu.sources <<'EOF'
Types: deb
URIs: https://mirrors.tuna.tsinghua.edu.cn/ubuntu/
Suites: noble noble-updates noble-backports
Components: main restricted universe multiverse
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg

Types: deb
URIs: https://mirrors.tuna.tsinghua.edu.cn/ubuntu/
Suites: noble-security
Components: main restricted universe multiverse
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg
EOF

echo "sources replaced"
apt-get update -qq
echo "apt update done"
