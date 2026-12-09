"""读取一次串口会话的原始文本，提取结束事件和重量曲线。"""
import argparse
import csv
from pathlib import Path
from statistics import mean, stdev
from collections import defaultdict
from html import escape

def write_csv(path, columns, rows):
    with path.open("x", newline="", encoding="utf-8-sig") as f:
        out = csv.writer(f)
        out.writerow(columns.split(","))
        out.writerows(rows)

def curve(path, points):
    start = points[0][0]
    values = [((t-start) % (1 << 32) / 1000, n/1000) for t, n in points]
    width = max(values[-1][0], 0.1)
    low = min(0, min(y for _, y in values))
    high = max(1, max(y for _, y in values))
    def xy(x,y):
        return f"{65+675*x/width:.1f},{300-250*(y-low)/(high-low):.1f}"
    data = " ".join(xy(x,y) for x,y in values)
    with path.open("x",encoding="utf8") as f:
        f.write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 800 350">'
                '<rect width="800" height="350" fill="white"/>'
                '<g font-family="sans-serif" font-size="14" fill="#12364a">'
                '<text x="65" y="25">净重（克）</text>'
                '<path d="M65 50V300H740" stroke="#456" fill="none"/>'
                f'<text x="5" y="58">{high:.2f}</text><text x="5" y="300">{low:.2f}</text>'
                f'<text x="64" y="325">0</text><text x="620" y="325">{width:.2f} 秒</text>'
                f'<polyline points="{escape(data)}" stroke="#097d79" fill="none" stroke-width="2"/>'
                '</g></svg>')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log",type=Path,help="保存的串口纯文本，不加时间戳")
    parser.add_argument("--condition",required=True,help="储水高度、管路等试验条件")
    parser.add_argument("--date",required=True,help="试验日期")
    args = parser.parse_args()
    results, samples, warnings = [], [], []
    groups, traces = defaultdict(list), defaultdict(list)
    stage = None
    session = 0
    seen = set()
    for num, line in enumerate(args.log.read_text(encoding="utf-8-sig",errors="replace").splitlines(),1):
        try:
            if line.startswith("# STEP "):
                stage = int(line.split()[2])
                session += 1
            elif line.startswith("# LOG LOST"):
                warnings.append(f"第{num}行提示日志丢失")
            elif line.startswith("D,"):
                _,t,c,s,target,valid,raw,gross,net,duty,flow,stable,lead,reason,age = line.split(",")
                samples.append([session,stage,t,c,s,target,valid,raw,gross if valid=="1" else "",net if valid=="1" else "",duty,flow,stable,lead,reason,age])
                if valid=="1" and s in ("FAST","SLOW","WAIT BACK","BACK","SETTLE","TRIM"):
                    traces[session,int(c)].append((int(t),int(net)))
            elif line.startswith("END,"):
                _,c,s,target,valid,net,err,ms,trims,back,reason,cut,pred = line.split(",")
                c,target,net,err,ms,trims,back,cut,pred = map(int,(c,target,net,err,ms,trims,back,cut,pred))
                if not stage or (session,c) in seen or s not in ("DONE","FAULT","STOPPED"):
                    raise ValueError
                if valid not in ("0","1") or (valid=="1" and net-target*1000 != err):
                    raise ValueError
                ok = s=="DONE" and valid=="1" and reason=="OK"
                seen.add((session,c))
                result = [args.date,stage,session,c,target,s,net/1000 if valid=="1" else "",
                          err/1000 if ok else "",abs(err)/1000 if ok else "",ms/1000,
                          trims,back,args.condition,reason,cut/1000,pred/1000]
                results.append(result)
                groups[stage,target,back].append(result)
        except (ValueError, IndexError):
            warnings.append(f"第{num}行记录不完整、重复或缺少启动信息，已跳过")
    for key in set(traces)-seen:
        warnings.append(f"会话{key[0]}轮次{key[1]}缺少结束记录")
    for w in warnings:
        print(w)
    if not results and not samples:
        raise SystemExit("没有可识别的串口记录，未生成结果。")
    dest = args.log.with_name(args.log.stem+"_结果")
    dest.mkdir(exist_ok=False)
    write_csv(dest/"过程.csv","会话,阶段,时刻毫秒,轮次,状态,目标克,重量有效,原码,毛重毫克,净重毫克,有符号占空比,流量毫克每秒,稳定,补偿毫克,原因,样本年龄毫秒",samples)
    write_csv(dest/"逐次.csv","日期,阶段,会话,轮次,目标克,状态,结束读数克,误差克,绝对误差克,耗时秒,补液次数,回抽毫秒,储水条件,原因,首次停泵读数克,预计提前量克",results)
    rows = []
    for key, runs in sorted(groups.items()):
        good = [r for r in runs if r[7] != ""]
        errors = [r[7] for r in good]
        rows.append([*key,len(good),len(runs)-len(good),
                     round(mean(errors),4) if good else "",
                     max(map(abs,errors)) if good else "",
                     round(stdev(errors),4) if len(good)>1 else "",
                     round(mean(r[9] for r in good),3) if good else ""])
    write_csv(dest/"汇总.csv","阶段,目标克,回抽毫秒,正常完成数,异常或停止数,平均误差克,最大绝对误差克,样本标准差克,平均耗时秒",rows)
    for (session,c),pts in traces.items():
        if len(pts)>1:
            curve(dest/f"会话{session}_轮次{c}.svg",pts)
    print(f"提取{len(results)}条结束记录，{len(warnings)}项需核对。输出目录 {dest}")

if __name__ == "__main__":
    main()
