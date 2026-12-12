import React from "react";

export const LumiDeckLogo: React.FC<{ size?: number }> = ({ size = 34 }) => (
  <svg
    width={size}
    height={size}
    viewBox="0 0 512 512"
    fill="none"
    xmlns="http://www.w3.org/2000/svg"
    style={{ flexShrink: 0, display: "block" }}
    aria-label="LumiDeck Logo"
  >
    <defs>
      <linearGradient id="ld-bg" x1="48" y1="32" x2="464" y2="480" gradientUnits="userSpaceOnUse">
        <stop offset="0%" stopColor="#181C26" />
        <stop offset="100%" stopColor="#090B10" />
      </linearGradient>
      <linearGradient id="ld-ring" x1="96" y1="96" x2="416" y2="416" gradientUnits="userSpaceOnUse">
        <stop offset="0%" stopColor="#F6C36B" />
        <stop offset="50%" stopColor="#D4943A" />
        <stop offset="100%" stopColor="#38BDF8" />
      </linearGradient>
      <linearGradient id="ld-prism" x1="180" y1="160" x2="340" y2="352" gradientUnits="userSpaceOnUse">
        <stop offset="0%" stopColor="#FFE09E" stopOpacity="0.96" />
        <stop offset="55%" stopColor="#F5A623" stopOpacity="0.90" />
        <stop offset="100%" stopColor="#38BDF8" stopOpacity="0.92" />
      </linearGradient>
    </defs>
    <rect x="24" y="24" width="464" height="464" rx="112" fill="url(#ld-bg)" stroke="#2A3142" strokeWidth="8" />
    <circle cx="256" cy="256" r="160" stroke="url(#ld-ring)" strokeWidth="18" strokeDasharray="176 28 176 28 176 28" />
    <circle cx="256" cy="256" r="124" stroke="#2D3648" strokeWidth="4" fill="#0E121B" />
    <circle cx="256" cy="102" r="10" fill="#EF4444" />
    <polygon points="256,148 352,318 160,318" fill="url(#ld-prism)" stroke="#FFF3D6" strokeWidth="4" strokeLinejoin="round" />
    <polygon points="256,186 314,294 198,294" fill="#0B0E16" fillOpacity="0.80" />
    <line x1="112" y1="256" x2="204" y2="256" stroke="#FDE68A" strokeWidth="8" strokeLinecap="round" />
    <line x1="308" y1="242" x2="400" y2="208" stroke="#F59E0B" strokeWidth="8" strokeLinecap="round" />
    <line x1="308" y1="256" x2="406" y2="256" stroke="#38BDF8" strokeWidth="8" strokeLinecap="round" />
    <line x1="308" y1="270" x2="400" y2="304" stroke="#34D399" strokeWidth="8" strokeLinecap="round" />
  </svg>
);
