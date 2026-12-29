# 在 DGX 上執行（由 run.sh 經 ssh 送過去），每 5 秒回報一次，只讀不改
while :; do
nvidia-smi --query-gpu=utilization.gpu,temperature.gpu --format=csv,noheader,nounits | sed 's/^/G /'
nvidia-smi --query-compute-apps=used_memory,process_name --format=csv,noheader,nounits | sed 's/^/P /'
head -1 /proc/stat | sed 's/^/C /'
awk '/MemTotal|MemAvailable/{print "M",$1,$2}' /proc/meminfo
echo T $(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1)
echo D $(df -B1 --output=size,avail / | tail -1)
echo E; sleep 5; done
