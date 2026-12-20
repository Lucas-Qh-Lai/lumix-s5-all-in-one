import React, { useEffect, useState } from "react";
import { Pause, Play } from "lucide-react";

const BUTTON_RINGS = [
  { keyZh: "回放 ▶", keyEn: "PLAY ▶", left: "11.94%", top: "35.86%" },
  { keyZh: "AF-ON", keyEn: "AF-ON", left: "77.04%", top: "31.82%" },
];

export const LumixButtonGuide: React.FC<{
  readonly lang?: "zh" | "en";
  readonly active?: boolean;
  readonly children?: React.ReactNode;
}> = ({ lang = "zh", active = true, children }) => {
  const [stage, setStage] = useState<number>(1);
  const [playing, setPlaying] = useState<boolean>(true);

  useEffect(() => {
    if (!active || !playing) return;
    const timer = window.setTimeout(() => {
      setStage((s) => (s >= 2 ? 0 : s + 1));
    }, 2400);
    return () => window.clearTimeout(timer);
  }, [active, playing, stage]);

  const steps =
    lang === "zh"
      ? [
          {
            title: "先关机前在菜单关闭 Wi-Fi / 蓝牙，关机后切「单拍 S + P 档」",
            desc: "SD 卡先插回卡槽 1；左肩驱动拨盘切至单拍（S），右肩模式拨盘切至 P 档。",
          },
          {
            title: "同时按住机背「回放 ▶」与「AF-ON」不松手",
            desc: "对照右侧实拍机背图，双指分别按紧左上角回放键与右上角 AF-ON 键。",
          },
          {
            title: "保持双键按住并拨动电源至 ON，随后插入 USB-C 数据线",
            desc: "机身进入服务模式后再松手，插上支持数据传输的 USB-C 线连接电脑。",
          },
        ]
      : [
          {
            title: "Turn off Wi-Fi/BT, power OFF, set dials to SINGLE + P",
            desc: "Insert the SD card in Slot 1; set left Drive dial to Single (S) and right Mode dial to P.",
          },
          {
            title: "Hold rear [PLAY ▶] + [AF-ON] together",
            desc: "Press and hold both buttons highlighted on the real DC-S5 rear photo.",
          },
          {
            title: "Switch Power ON while holding, then plug USB-C",
            desc: "Release both keys once powered on in Service Mode, then connect a data USB-C cable.",
          },
        ];

  return (
    <section className="camera-guide" aria-label="LUMIX S5 Service Mode Button Guide">
      <div>
        <ol className="camera-guide__list">
          {steps.map((s, idx) => (
            <li
              key={s.title}
              aria-current={stage === idx ? "step" : undefined}
              onClick={() => {
                setStage(idx);
                setPlaying(false);
              }}
              style={{ cursor: "pointer" }}
            >
              <strong>{s.title}</strong>
              <p>{s.desc}</p>
            </li>
          ))}
        </ol>
        {children}
      </div>

      <figure className="camera-guide__figure" data-stage={stage} data-playing={playing && active}>
        <div className="camera-guide__surface">
          <div className="camera-guide__photo">
            <img
              src="./images/dc-s5-back.webp"
              alt={lang === "zh" ? "松下 DC-S5 / S5D 机背按键实拍图" : "Panasonic DC-S5 rear buttons"}
              width="1080"
              height="792"
            />
            {BUTTON_RINGS.map((b) => (
              <span
                key={b.keyEn}
                className="camera-guide__ring"
                style={{ left: b.left, top: b.top }}
                aria-hidden="true"
              >
                <span>{lang === "zh" ? b.keyZh : b.keyEn}</span>
              </span>
            ))}
          </div>
        </div>
        <figcaption>
          <span className="camera-guide__power">
            <span className={`camera-guide__power-dot ${stage === 2 ? "on" : ""}`} />
            {stage === 2 ? (lang === "zh" ? "POWER ON · 服务模式" : "POWER ON · Service Mode") : "POWER OFF"}
          </span>
          <button
            type="button"
            className="camera-guide__play"
            onClick={() => setPlaying((p) => !p)}
          >
            {playing ? <Pause size={13} /> : <Play size={13} />}
            {playing
              ? lang === "zh"
                ? "暂停动画"
                : "Pause"
              : lang === "zh"
                ? "演示按键"
                : "Play Demo"}
          </button>
        </figcaption>
      </figure>
    </section>
  );
};
