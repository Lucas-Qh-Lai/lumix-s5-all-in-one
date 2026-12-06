export interface GithubReleaseAsset {
  readonly name: string;
  readonly browser_download_url: string;
  readonly size: number;
}

export interface GithubReleaseApiPayload {
  readonly tag_name?: unknown;
  readonly name?: unknown;
  readonly html_url?: unknown;
  readonly published_at?: unknown;
  readonly body?: unknown;
  readonly assets?: unknown;
}

export type ReleaseCheckStatus = "up_to_date" | "update_available" | "no_release" | "error";

export interface ReleaseCheckResult {
  readonly status: ReleaseCheckStatus;
  readonly currentVersion: string;
  readonly latestVersion: string | null;
  readonly hasUpdate: boolean;
  readonly releaseName: string | null;
  readonly publishedAt: string | null;
  readonly releaseUrl: string;
  readonly downloadUrl: string | null;
  readonly downloadAssetName: string | null;
  readonly notes: string;
  readonly checkedAt: string;
  readonly error?: string;
}

function parseSemverParts(raw: string): number[] {
  const cleaned = raw.trim().replace(/^[vV]/, "").split("-")[0] ?? "";
  return cleaned
    .split(".")
    .map((segment) => {
      const m = /^\d+/.exec(segment.trim());
      return m ? Number.parseInt(m[0], 10) : 0;
    });
}

/**
 * Compare two semver strings.
 * Returns -1 when current < latest (update available), 0 when equal, 1 when current > latest.
 */
export function compareSemver(current: string, latest: string): number {
  const a = parseSemverParts(current);
  const b = parseSemverParts(latest);
  const len = Math.max(a.length, b.length, 3);
  for (let i = 0; i < len; i += 1) {
    const va = a[i] ?? 0;
    const vb = b[i] ?? 0;
    if (va < vb) return -1;
    if (va > vb) return 1;
  }
  return 0;
}

export function normalizeVersionTag(tag: string): string {
  return tag.trim().replace(/^[vV]/, "");
}

export function pickPlatformAsset(
  assets: readonly GithubReleaseAsset[],
  platform: string,
): GithubReleaseAsset | null {
  if (assets.length === 0) return null;

  if (platform === "darwin") {
    const dmgArm = assets.find(
      (a) => a.name.toLowerCase().endsWith(".dmg") && /(arm64|mac)/i.test(a.name),
    );
    if (dmgArm) return dmgArm;
    const anyDmg = assets.find((a) => a.name.toLowerCase().endsWith(".dmg"));
    if (anyDmg) return anyDmg;
  }

  if (platform === "win32") {
    const winSetup = assets.find(
      (a) => a.name.toLowerCase().endsWith(".exe") && /(setup|x64|win)/i.test(a.name),
    );
    if (winSetup) return winSetup;
    const anyExe = assets.find((a) => a.name.toLowerCase().endsWith(".exe"));
    if (anyExe) return anyExe;
  }

  const anyInstaller = assets.find((a) => /\.(dmg|exe|appimage|zip)$/i.test(a.name));
  return anyInstaller ?? assets[0] ?? null;
}

function extractAssets(rawAssets: unknown): GithubReleaseAsset[] {
  if (!Array.isArray(rawAssets)) return [];
  const list: GithubReleaseAsset[] = [];
  for (const item of rawAssets) {
    if (!item || typeof item !== "object") continue;
    const record = item as Record<string, unknown>;
    if (typeof record.name === "string" && typeof record.browser_download_url === "string") {
      list.push({
        name: record.name,
        browser_download_url: record.browser_download_url,
        size: typeof record.size === "number" ? record.size : 0,
      });
    }
  }
  return list;
}

export function parseGithubRelease(
  payload: GithubReleaseApiPayload,
  currentVersion: string,
  platform: string,
  fallbackReleasesUrl: string,
): ReleaseCheckResult {
  const checkedAt = new Date().toISOString();
  const rawTag = typeof payload.tag_name === "string" ? payload.tag_name.trim() : "";
  if (!rawTag) {
    return {
      status: "no_release",
      currentVersion,
      latestVersion: null,
      hasUpdate: false,
      releaseName: null,
      publishedAt: null,
      releaseUrl: fallbackReleasesUrl,
      downloadUrl: null,
      downloadAssetName: null,
      notes: "",
      checkedAt,
    };
  }

  const latestVersion = normalizeVersionTag(rawTag);
  const hasUpdate = compareSemver(currentVersion, latestVersion) < 0;
  const releaseUrl =
    typeof payload.html_url === "string" && payload.html_url.startsWith("https://")
      ? payload.html_url
      : fallbackReleasesUrl;
  const assets = extractAssets(payload.assets);
  const pickedAsset = pickPlatformAsset(assets, platform);

  return {
    status: hasUpdate ? "update_available" : "up_to_date",
    currentVersion,
    latestVersion,
    hasUpdate,
    releaseName: typeof payload.name === "string" && payload.name.trim() ? payload.name.trim() : rawTag,
    publishedAt: typeof payload.published_at === "string" ? payload.published_at : null,
    releaseUrl,
    downloadUrl: pickedAsset ? pickedAsset.browser_download_url : releaseUrl,
    downloadAssetName: pickedAsset ? pickedAsset.name : null,
    notes: typeof payload.body === "string" ? payload.body.trim() : "",
    checkedAt,
  };
}

export async function checkGithubReleaseUpdate(
  repoSlug: string,
  currentVersion: string,
  platform: string,
  fetchFn: typeof fetch = fetch,
): Promise<ReleaseCheckResult> {
  const checkedAt = new Date().toISOString();
  const releasesUrl = `https://github.com/${repoSlug}/releases`;
  const apiUrl = `https://api.github.com/repos/${repoSlug}/releases/latest`;
  const controller = new AbortController();
  const timeoutId = setTimeout(() => controller.abort(), 10_000);

  try {
    const response = await fetchFn(apiUrl, {
      method: "GET",
      headers: {
        Accept: "application/vnd.github+json",
        "User-Agent": `LumiDeck-App/${currentVersion}`,
      },
      signal: controller.signal,
    });

    if (response.status === 404) {
      return {
        status: "no_release",
        currentVersion,
        latestVersion: null,
        hasUpdate: false,
        releaseName: null,
        publishedAt: null,
        releaseUrl: releasesUrl,
        downloadUrl: null,
        downloadAssetName: null,
        notes: "",
        checkedAt,
      };
    }

    if (!response.ok) {
      return {
        status: "error",
        currentVersion,
        latestVersion: null,
        hasUpdate: false,
        releaseName: null,
        publishedAt: null,
        releaseUrl: releasesUrl,
        downloadUrl: null,
        downloadAssetName: null,
        notes: "",
        checkedAt,
        error: `GitHub API HTTP ${response.status}`,
      };
    }

    const payload = (await response.json()) as GithubReleaseApiPayload;
    return parseGithubRelease(payload, currentVersion, platform, releasesUrl);
  } catch (err) {
    const msg = err instanceof Error ? err.message : String(err);
    return {
      status: "error",
      currentVersion,
      latestVersion: null,
      hasUpdate: false,
      releaseName: null,
      publishedAt: null,
      releaseUrl: releasesUrl,
      downloadUrl: null,
      downloadAssetName: null,
      notes: "",
      checkedAt,
      error: msg,
    };
  } finally {
    clearTimeout(timeoutId);
  }
}
