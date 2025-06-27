# -*- coding: utf-8 -*-
import subprocess
import re
import csv
from datetime import datetime
import json
import tempfile
import os

# ========== 配置参数 ==========
url = "http://localhost:8080/user_register"
data_file_path = "data.json"
total_requests = 1000
concurrency_levels = [100, 150, 200]

# ========== 提前加载 JSON 数据 ==========
with open(data_file_path, 'r', encoding='utf-8') as f:
    json_data = f.read()

# 使用临时文件写入 json（避免 hey 命令中参数过长）
temp_json = tempfile.NamedTemporaryFile(delete=False, mode='w', suffix=".json", encoding='utf-8')
temp_json.write(json_data)
temp_json.close()

# ========== 正则解析指标 ==========
re_total = re.compile(r"Total:\s+([0-9.]+)")
re_avg = re.compile(r"Average:\s+([0-9.]+)")
re_rps = re.compile(r"Requests/sec:\s+([0-9.]+)")

# ========== 结果存储 ==========
results = []

# ========== 执行压测 ==========
for c in concurrency_levels:
    print(f"\n🚀 Running: hey -n {total_requests} -c {c} -m POST {url}")
    try:
        proc = subprocess.Popen(
            [
                "hey",
                "-n", str(total_requests),
                "-c", str(c),
                "-m", "POST",
                "-H", "Content-Type: application/json",
                "-d", f"@{temp_json.name}",
                url
            ],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            encoding='utf-8'
        )
        stdout, stderr = proc.communicate()
        output = stdout

        # 解析性能指标
        total_time = re_total.search(output)
        avg_latency = re_avg.search(output)
        rps = re_rps.search(output)

        if total_time and avg_latency and rps:
            results.append({
                "Concurrency": c,
                "TotalTime(s)": float(total_time.group(1)),
                "AvgLatency(s)": float(avg_latency.group(1)),
                "RequestsPerSec": float(rps.group(1))
            })
        else:
            print("⚠️ 解析失败，请求可能失败")
            results.append({
                "Concurrency": c,
                "TotalTime(s)": None,
                "AvgLatency(s)": None,
                "RequestsPerSec": None
            })
    except Exception as e:
        print(f"❌ Error: {e}")
        results.append({
            "Concurrency": c,
            "TotalTime(s)": None,
            "AvgLatency(s)": None,
            "RequestsPerSec": None
        })

# ========== 写入CSV文件 ==========
filename = f"hey_post_results_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
with open(filename, "w", newline='') as f:
    writer = csv.DictWriter(f, fieldnames=["Concurrency", "TotalTime(s)", "AvgLatency(s)", "RequestsPerSec"])
    writer.writeheader()
    writer.writerows(results)

# ========== 清理临时文件 ==========
os.unlink(temp_json.name)

print(f"\n✅ 所有POST压测完成，结果保存在文件: {filename}")
