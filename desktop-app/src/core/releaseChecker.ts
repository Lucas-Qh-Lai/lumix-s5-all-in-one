import { RELEASES_API_URL, RELEASES_PAGE_URL } from "./constants.js";

export interface ReleaseCheckResult {
  ok: boolean;
  currentVersion: string;
  latestVersion: string;
  hasUpdate: boolean;
  releaseUrl: string;
  matchedAssetUrl: string | null;
  matchedAssetName: string | null;
  error?: string;
}

export function compareSemver(a: string, b: string): number {
  const pa = a.replace(/^v/i, "").split(".").map((n) => parseInt(n, 10) || 0);
  const pb = b.replace(/^v/i, "").split(".").map((n) => parseInt(n, 10) || 0);
  for (let i = 0; i < 3; i++) {
    if ((pa[i] ?? 0) !== (pb[i] ?? 0)) return (pa[i] ?? 0) - (pb[i] ?? 0);
  }
  return 0;
}

export function pickPlatformAsset(
  assets: Array<{ name: string; browser_download_url: string }>,
  platform: string,
  arch = "arm64"
): { name: string; url: string } | null {
  if (platform === "win32") {
    const win = assets.find((a) => /\.exe$/i.test(a.name));
    return win ? { name: win.name, url: win.browser_download_url } : null;
  }
  if (platform === "darwin") {
    const exact = assets.find((a) => /\.dmg$/i.test(a.name) && a.name.toLowerCase().includes(arch.toLowerCase()));
    const anyMac = assets.find((a) => /\.dmg$/i.test(a.name));
    const chosen = exact ?? anyMac;
    return chosen ? { name: chosen.name, url: chosen.browser_download_url } : null;
  }
  if (platform === "linux") {
    const normArch = arch === "x64" ? "x86_64" : arch;
    const exact = assets.find(
      (a) =>
        /\.AppImage$/i.test(a.name) &&
        (a.name.toLowerCase().includes(arch.toLowerCase()) || a.name.toLowerCase().includes(normArch.toLowerCase()))
    );
    const anyLinux = assets.find((a) => /\.AppImage$/i.test(a.name));
    const chosen = exact ?? anyLinux;
    return chosen ? { name: chosen.name, url: chosen.browser_download_url } : null;
  }
  return null;
}

export async function checkLatestRelease(
  currentVersion: string,
  platform: string,
  arch = "arm64"
): Promise<ReleaseCheckResult> {
  try {
    const resp = await fetch(RELEASES_API_URL, {
      headers: { Accept: "application/vnd.github+json", "User-Agent": `LumiPrism/${currentVersion}` },
    });
    if (!resp.ok) {
      return {
        ok: false,
        currentVersion,
        latestVersion: currentVersion,
        hasUpdate: false,
        releaseUrl: RELEASES_PAGE_URL,
        matchedAssetUrl: null,
        matchedAssetName: null,
        error: `HTTP ${resp.status}`,
      };
    }
    const data = (await resp.json()) as any;
    const latest = String(data.tag_name || currentVersion).replace(/^v/i, "");
    const asset = pickPlatformAsset(Array.isArray(data.assets) ? data.assets : [], platform, arch);
    return {
      ok: true,
      currentVersion,
      latestVersion: latest,
      hasUpdate: compareSemver(latest, currentVersion) > 0,
      releaseUrl: data.html_url || RELEASES_PAGE_URL,
      matchedAssetUrl: asset?.url ?? null,
      matchedAssetName: asset?.name ?? null,
    };
  } catch (err) {
    return {
      ok: false,
      currentVersion,
      latestVersion: currentVersion,
      hasUpdate: false,
      releaseUrl: RELEASES_PAGE_URL,
      matchedAssetUrl: null,
      matchedAssetName: null,
      error: err instanceof Error ? err.message : String(err),
    };
  }
}
