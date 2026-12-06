import React, { useEffect, useState } from "react";
import { ArrowRight, Pause, Play } from "lucide-react";

const BUTTON_RINGS = [
  { keyZh: "回放 ▶", keyEn: "PLAY ▶", left: "11.94%", top: "35.86%" },
  { keyZh: "AF-ON", keyEn: "AF-ON", left: "77.04%", top: "31.82%" },
];

export const LumixButtonGuide: React.FC<{
  readonly lang: "zh" | "en";
  readonly active?: boolean;
  readonly children?: React.ReactNode;
}> = ({ lang, active = true, children }) => {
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
            title: "先将相机关机，拨盘切至「单拍 + P 档」",
            desc: "左肩驱动拨盘放在单拍（S），右肩模式拨盘放在 P 档，避免停在 iA 或录像档。",
          },
          {
            title: "同时按住机背「回放 ▶」与「AF-ON」不松手",
            desc: "参考右侧实拍机背图，双指分别稳稳按住左上角回放键与右上角 AF-ON 键。",
          },
          {
            title: "保持按住并拨动电源至 ON，随后插入 USB-C 线",
            desc: "机身进入服务模式后再松手，插好支持数据传输的 USB-C 线连接电脑即可识别。",
          },
        ]
      : [
          {
            title: "Power OFF, set top dials to SINGLE + P",
            desc: "Set the left Drive dial to Single and the right Mode dial to P.",
          },
          {
            title: "Hold rear [PLAY ▶] + [AF-ON] together",
            desc: "Press and hold both buttons marked on the real DC-S5 back photo.",
          },
          {
            title: "Switch Power ON while holding, then plug USB-C",
            desc: "Release both buttons once powered on, then connect a data-capable USB-C cable.",
          },
        ];

  return (
    <section className="camera-guide" aria-label="LUMIX S5 Service Mode Button Guide">
      <div>
        <ol className="camera-guide__list">
          {steps.map((s, idx) => (
            <li key={s.title} aria-current={stage === idx ? "step" : undefined}>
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
              alt={lang === "zh" ? "松下 DC-S5 机背按键实拍图" : "Panasonic DC-S5 rear buttons"}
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
            {stage === 2 ? "POWER ON" : "POWER OFF"}
          </span>
          <button
            type="button"
            className="camera-guide__play"
            onClick={() => setPlaying((p) => !p)}
          >
            {playing ? <Pause size={13} /> : <Play size={13} />}
            {playing
              ? lang === "zh"
                ? "暂停演示"
                : "Pause Demo"
              : lang === "zh"
                ? "演示按键"
                : "Play Demo"}
          </button>
        </figcaption>
      </figure>
    </section>
  );
};

export const CameraFrontStudioCard: React.FC<{
  readonly lang: "zh" | "en";
  readonly onGoUsb: () => void;
}> = ({ lang, onGoUsb }) => {
  return (
    <div className="front-studio-grid">
      <div className="studio-photo-card">
        <img
          src="./images/dc-s5-front.webp"
          alt="Panasonic Lumix DC-S5"
          width="961"
          height="801"
        />
        <div style={{ fontSize: 11.5, fontWeight: 700, color: "#475569", marginTop: 4 }}>
          Panasonic LUMIX DC-S5 · {lang === "zh" ? "仅限初代 S5 机身 (FW V2.90)" : "Original DC-S5 Only (FW V2.90)"}
        </div>
      </div>

      <div className="inset-group">
        <div className="inset-row">
          <div>
            <div style={{ fontSize: 13.5, fontWeight: 750 }}>
              {lang === "zh" ? "1. 下载并核对松下官方 V2.90 固件" : "1. Download & verify official V2.90 firmware"}
            </div>
            <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
              {lang === "zh" ? "支持点击下方按钮一键直达松下官网下载页" : "Use the 1-click official Panasonic download button below"}
            </div>
          </div>
          <span className="badge stable">STEP 1</span>
        </div>
        <div className="inset-row">
          <div>
            <div style={{ fontSize: 13.5, fontWeight: 750 }}>
              {lang === "zh" ? "2. 通过 USB 进入服务模式并安全更新" : "2. Connect via USB service mode & update"}
            </div>
            <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
              {lang === "zh" ? "配备实拍机背按键演示，拔线不关机直刷即可" : "Clear rear camera photo demo — never reboot after bypass"}
            </div>
          </div>
          <span className="badge warning">STEP 2</span>
        </div>
        <div className="inset-row">
          <div>
            <div style={{ fontSize: 13.5, fontWeight: 750 }}>
              {lang === "zh" ? "3. 机内 7 页触控控制中心随心开关" : "3. 7-page touch Control Center inside camera"}
            </div>
            <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
              {lang === "zh" ? "稳健功能与第 7 页实验功能独立分区，随时一键复原" : "Experimental toggles isolated cleanly on Page 7 with 1-click reset"}
            </div>
          </div>
          <button type="button" className="pill-btn" onClick={onGoUsb}>
            {lang === "zh" ? "查看按键演示" : "Button Guide"}
            <ArrowRight size={13} />
          </button>
        </div>
      </div>
    </div>
  );
};

export const RescueStepsStrip: React.FC<{ readonly lang: "zh" | "en" }> = ({ lang }) => {
  const steps =
    lang === "zh"
      ? [
          { n: "1", t: "拔出电池", s: "确保机身完全断电" },
          { n: "2", t: "拨到自拍档", s: "左肩拨盘切至自拍" },
          { n: "3", t: "电源先拨 ON", s: "无电池状态下开启" },
          { n: "4", t: "按住 PLAY+AF-ON", s: "双键按紧不要松手" },
          { n: "5", t: "插入电池盲刷", s: "自动刷回官方 V2.90", final: true },
        ]
      : [
          { n: "1", t: "Pull Battery", s: "Power down completely" },
          { n: "2", t: "Self-Timer Dial", s: "Left dial to self-timer" },
          { n: "3", t: "Switch Power ON", s: "Before inserting battery" },
          { n: "4", t: "Hold PLAY+AF-ON", s: "Keep both keys pressed" },
          { n: "5", t: "Insert Battery", s: "Auto-flashes stock V2.90", final: true },
        ];

  return (
    <div className="rescue-steps-strip">
      {steps.map((st) => (
        <div key={st.n} className={`rescue-step-pill ${st.final ? "final" : ""}`}>
          <div style={{ fontSize: 11, fontWeight: 800, color: st.final ? "var(--red)" : "var(--cyan)" }}>
            STEP {st.n}
          </div>
          <div style={{ fontSize: 13.5, fontWeight: 800 }}>{st.t}</div>
          <div style={{ fontSize: 11.5, color: "var(--text-muted)" }}>{st.s}</div>
        </div>
      ))}
    </div>
  );
};
