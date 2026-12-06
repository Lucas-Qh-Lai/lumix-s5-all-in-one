import React from "react";

export const CameraTopDiagram: React.FC<{ readonly lang: "zh" | "en" }> = ({ lang }) => {
  return (
    <svg viewBox="0 0 460 220" className="diagram-svg" role="img" aria-label="LUMIX S5 Top Dials">
      <defs>
        <linearGradient id="bodyGrad" x1="0" y1="0" x2="1" y2="1">
          <stop offset="0%" stopColor="#1E2532" />
          <stop offset="100%" stopColor="#0E131B" />
        </linearGradient>
      </defs>
      {/* Camera Top Silhouette */}
      <rect x="28" y="46" width="404" height="128" rx="22" fill="url(#bodyGrad)" stroke="rgba(255,255,255,0.22)" strokeWidth="2" />
      {/* EVF Prism hump */}
      <rect x="172" y="28" width="116" height="96" rx="14" fill="#151B25" stroke="rgba(255,255,255,0.25)" strokeWidth="2" />
      <text x="230" y="76" textAnchor="middle" fill="#94A3B8" fontSize="13" fontWeight="700">HOT SHOE / EVF</text>

      {/* Left Drive Dial (SINGLE) */}
      <circle cx="98" cy="108" r="34" fill="#0B0F17" stroke="#38BDF8" strokeWidth="3" />
      <circle cx="98" cy="108" r="39" fill="none" stroke="#38BDF8" strokeOpacity="0.35" strokeWidth="2" strokeDasharray="4 4" />
      <text x="98" y="104" textAnchor="middle" fill="#38BDF8" fontSize="13" fontWeight="800">SINGLE</text>
      <text x="98" y="121" textAnchor="middle" fill="#E2E8F0" fontSize="10">
        {lang === "zh" ? "左肩单拍档" : "Drive Dial"}
      </text>

      {/* Right Mode Dial (P) */}
      <circle cx="348" cy="106" r="35" fill="#0B0F17" stroke="#FBBF24" strokeWidth="3" />
      <circle cx="348" cy="106" r="41" fill="none" stroke="#FBBF24" strokeOpacity="0.35" strokeWidth="2" strokeDasharray="4 4" />
      <text x="348" y="104" textAnchor="middle" fill="#FBBF24" fontSize="22" fontWeight="900">P</text>
      <text x="348" y="122" textAnchor="middle" fill="#E2E8F0" fontSize="10">
        {lang === "zh" ? "右肩 P 档" : "Mode = P"}
      </text>

      {/* Red REC Button & Shutter */}
      <circle cx="394" cy="142" r="14" fill="#18202C" stroke="rgba(255,255,255,0.35)" strokeWidth="1.5" />
      <circle cx="364" cy="154" r="8" fill="#EF4444" />
      <text x="230" y="202" textAnchor="middle" fill="#CBD5E1" fontSize="13" fontWeight="600">
        {lang === "zh"
          ? "步骤 1：左肩拨盘切至「单拍」，右肩拨盘切至「P 档（非 iA）」"
          : "Step 1: Left Drive Dial = SINGLE, Right Mode Dial = P"}
      </text>
    </svg>
  );
};

export const CameraRearDiagram: React.FC<{ readonly lang: "zh" | "en" }> = ({ lang }) => {
  return (
    <svg viewBox="0 0 460 220" className="diagram-svg" role="img" aria-label="LUMIX S5 Rear Combo">
      <rect x="28" y="34" width="404" height="148" rx="20" fill="#111722" stroke="rgba(255,255,255,0.22)" strokeWidth="2" />
      {/* Vari-Angle LCD */}
      <rect x="46" y="54" width="236" height="114" rx="10" fill="#070A0F" stroke="rgba(56,189,248,0.35)" strokeWidth="1.5" />
      <text x="164" y="106" textAnchor="middle" fill="#38BDF8" fontSize="15" fontWeight="800">USB-C → PC(Tether)</text>
      <text x="164" y="128" textAnchor="middle" fill="#94A3B8" fontSize="12">VID:PID = 04DA:2370</text>

      {/* PLAY button (top-left highlighted) */}
      <rect x="304" y="50" width="48" height="28" rx="8" fill="rgba(16,185,129,0.22)" stroke="#10B981" strokeWidth="2.5" />
      <text x="328" y="68" textAnchor="middle" fill="#6EE7B7" fontSize="12" fontWeight="800">PLAY ▶</text>

      {/* AF ON button (right highlighted) */}
      <circle cx="386" cy="70" r="20" fill="rgba(251,191,36,0.22)" stroke="#FBBF24" strokeWidth="2.5" />
      <text x="386" y="74" textAnchor="middle" fill="#FDE68A" fontSize="12" fontWeight="900">AF ON</text>

      {/* Power Switch */}
      <rect x="366" y="114" width="44" height="24" rx="12" fill="#1E293B" stroke="rgba(255,255,255,0.3)" />
      <text x="388" y="130" textAnchor="middle" fill="#F8FAFC" fontSize="11" fontWeight="700">ON</text>

      {/* Control Wheel */}
      <circle cx="332" cy="128" r="24" fill="#0B0F17" stroke="rgba(255,255,255,0.22)" strokeWidth="2" />
      <text x="332" y="132" textAnchor="middle" fill="#94A3B8" fontSize="10" fontWeight="700">SET</text>

      <text x="230" y="204" textAnchor="middle" fill="#CBD5E1" fontSize="13" fontWeight="600">
        {lang === "zh"
          ? "步骤 2：关机状态下同时按住 [PLAY] + [AF ON] 并拨动电源开机，随后插 USB"
          : "Step 2: Power OFF -> Hold [PLAY] + [AF ON] -> Power ON -> Plug USB"}
      </text>
    </svg>
  );
};

export const RescueChannel4Diagram: React.FC<{ readonly lang: "zh" | "en" }> = ({ lang }) => {
  const steps =
    lang === "zh"
      ? ["1. 拔出电池", "2. 拨至自拍", "3. 电源先 ON", "4. 按AF-ON+PLAY", "5. 冷插电池盲刷"]
      : ["1. Pull Battery", "2. Self-Timer", "3. Switch ON", "4. Hold Combo", "5. Cold Insert"];

  return (
    <svg viewBox="0 0 680 96" className="diagram-svg" role="img" aria-label="Channel 4 Cold Battery Sequence">
      {steps.map((label, idx) => {
        const x = 10 + idx * 134;
        const accent = idx === 4 ? "#EF4444" : "#38BDF8";
        return (
          <g key={label}>
            <rect
              x={x}
              y="14"
              width="120"
              height="64"
              rx="14"
              fill={idx === 4 ? "rgba(239,68,68,0.16)" : "rgba(56,189,248,0.10)"}
              stroke={accent}
              strokeWidth="1.8"
            />
            <text x={x + 60} y="51" textAnchor="middle" fill="#F8FAFC" fontSize="13.5" fontWeight="800">
              {label}
            </text>
            {idx < 4 && (
              <text x={x + 127} y="52" textAnchor="middle" fill="#64748B" fontSize="16" fontWeight="900">
                →
              </text>
            )}
          </g>
        );
      })}
    </svg>
  );
};
