import React from "react";

interface LumiPrismLogoProps {
  size?: number;
  className?: string;
}

/**
 * LumiPrism (光棱) Minimalist Emblem:
 * Obsidian camera-body squircle + machined L-Mount bayonet ring +
 * signature crimson alignment dot + two-tone miter-joined optical "L" prism.
 */
export const LumiPrismLogo: React.FC<LumiPrismLogoProps> = ({ size = 36, className = "" }) => {
  const uid = React.useId().replace(/:/g, "");
  return (
    <svg
      xmlns="http://www.w3.org/2000/svg"
      viewBox="0 0 512 512"
      width={size}
      height={size}
      fill="none"
      className={className}
      aria-label="LumiPrism 光棱"
    >
      <defs>
        <linearGradient id={`bg-${uid}`} x1="56" y1="24" x2="456" y2="488" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#1C2230" />
          <stop offset="52%" stopColor="#0F131B" />
          <stop offset="100%" stopColor="#080A0E" />
        </linearGradient>
        <radialGradient id={`sh-${uid}`} cx="50%" cy="12%" r="70%">
          <stop offset="0%" stopColor="#FFFFFF" stopOpacity="0.11" />
          <stop offset="58%" stopColor="#FFFFFF" stopOpacity="0.02" />
          <stop offset="100%" stopColor="#FFFFFF" stopOpacity="0" />
        </radialGradient>
        <linearGradient id={`rg-${uid}`} x1="96" y1="96" x2="416" y2="416" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#F8FAFC" stopOpacity="0.96" />
          <stop offset="52%" stopColor="#94A3B8" stopOpacity="0.78" />
          <stop offset="100%" stopColor="#475569" stopOpacity="0.58" />
        </linearGradient>
        <linearGradient id={`pw-${uid}`} x1="196" y1="158" x2="246" y2="346" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#FFFFFF" />
          <stop offset="100%" stopColor="#CBD5E1" />
        </linearGradient>
        <linearGradient id={`ab-${uid}`} x1="200" y1="300" x2="344" y2="346" gradientUnits="userSpaceOnUse">
          <stop offset="0%" stopColor="#F59E0B" />
          <stop offset="55%" stopColor="#FBBF24" />
          <stop offset="100%" stopColor="#FDE047" />
        </linearGradient>
        <radialGradient id={`gl-${uid}`} cx="52%" cy="60%" r="36%">
          <stop offset="0%" stopColor="#F59E0B" stopOpacity="0.20" />
          <stop offset="100%" stopColor="#F59E0B" stopOpacity="0" />
        </radialGradient>
      </defs>
      <rect x="24" y="24" width="464" height="464" rx="112" fill={`url(#bg-${uid})`} />
      <rect x="24" y="24" width="464" height="464" rx="112" fill={`url(#sh-${uid})`} />
      <rect x="26" y="26" width="460" height="460" rx="110" stroke="#FFFFFF" strokeOpacity="0.12" strokeWidth="4" />
      <circle cx="256" cy="256" r="168" fill={`url(#gl-${uid})`} />
      <path d="M 387.5 190.5 A 147 147 0 1 1 321.5 124.5" stroke={`url(#rg-${uid})`} strokeWidth="20" strokeLinecap="round" />
      <circle cx="360" cy="152" r="19" fill="#E11D48" />
      <path d="M 198 158 L 246 158 L 246 298 L 198 346 Z" fill={`url(#pw-${uid})`} />
      <path d="M 246 298 L 342 298 L 342 346 L 198 346 Z" fill={`url(#ab-${uid})`} />
    </svg>
  );
};

export const LumiDeckLogo = LumiPrismLogo;
