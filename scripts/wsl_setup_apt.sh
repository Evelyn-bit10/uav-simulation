#!/bin/bash
# 把 Ubuntu 22.04 的 apt 源换成清华镜像，并更新索引。
# 用法： wsl -d Ubuntu-22.04 -u root -e bash /mnt/d/UAV_simulation/scripts/wsl_setup_apt.sh
set -e

STAMP=$(date +%Y%m%d_%H%M%S)
if [ -f /etc/apt/sources.list ]; then
    cp /etc/apt/sources.list "/etc/apt/sources.list.bak.${STAMP}"
    echo "backup -> /etc/apt/sources.list.bak.${STAMP}"
fi

cat > /etc/apt/sources.list <<'EOF'
deb https://mirrors.tuna.tsinghua.edu.cn/ubuntu/ jammy main restricted universe multiverse
deb https://mirrors.tuna.tsinghua.edu.cn/ubuntu/ jammy-updates main restricted universe multiverse
deb https://mirrors.tuna.tsinghua.edu.cn/ubuntu/ jammy-backports main restricted universe multiverse
deb https://mirrors.tuna.tsinghua.edu.cn/ubuntu/ jammy-security main restricted universe multiverse
EOF

echo "sources.list replaced"
apt-get update -qq
echo "apt update done"
