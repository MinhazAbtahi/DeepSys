import { motion, AnimatePresence } from "framer-motion";
import { useCallback, useEffect, useMemo, useState } from "react";

type SystemStats = {
  type: string;
  cpu: number;
  memory: { total: number; used: number; free: number };
  disk?: { volumes: Array<{ mount: string; used: number; total: number }> };
  network?: { interfaces: Array<{ name: string; in: number; out: number }> };
  display?: {
    valid: boolean;
    presents_per_sec: number;
    sync_refreshes_per_sec: number;
    present_total: number;
    refresh_total: number;
  };
  file_activity?: Array<{ path: string; api: string }>;
  processes: Array<{ pid: number; name: string; cpu: number; memory: number }>;
};

function resolveWsUrl(): string {
  const env = import.meta.env.VITE_WS_URL;
  if (typeof env === "string" && env.length > 0) return env;
  if (import.meta.env.DEV) {
    const { protocol, host } = window.location;
    return `${protocol === "https:" ? "wss" : "ws"}://${host}/ws`;
  }
  if (typeof window !== "undefined") {
    const { protocol, host } = window.location;
    if (protocol === "http:" || protocol === "https:")
      return `${protocol === "https:" ? "wss" : "ws"}://${host}/ws`;
  }
  return "ws://127.0.0.1:8765/ws";
}

const WS_URL = resolveWsUrl();

function formatShort(n: number): string {
  if (!Number.isFinite(n) || n < 0) return "—";
  if (n >= 1 << 30) return `${(n / (1 << 30)).toFixed(1)}G`;
  if (n >= 1 << 20) return `${(n / (1 << 20)).toFixed(1)}M`;
  if (n >= 1 << 10) return `${(n / (1 << 10)).toFixed(0)}K`;
  return `${Math.round(n)}`;
}

function bottleneckHint(s: SystemStats): string | null {
  const mp = s.memory.total > 0 ? s.memory.used / s.memory.total : 0;
  if (mp >= 0.92) return "Likely bottleneck: memory pressure";
  if (s.cpu >= 93) return "Likely bottleneck: CPU saturation";
  if (s.cpu >= 78 && mp >= 0.82) return "Potential bottleneck: CPU + memory contention";
  return null;
}

function alertBanner(s: SystemStats): { kind: "warn" | "danger"; msg: string } | null {
  const mp = s.memory.total > 0 ? s.memory.used / s.memory.total : 0;
  if (mp >= 0.94) return { kind: "danger", msg: "Critical memory usage — closing apps may help." };
  if (s.cpu >= 88) return { kind: "warn", msg: "High CPU load sustained." };
  const top = [...s.processes].sort((a, b) => b.cpu - a.cpu)[0];
  if (top && top.cpu >= 55 && top.memory > 2 * 1024 * 1024 * 1024)
    return { kind: "warn", msg: `${top.name.split("\\").pop()} using heavy CPU + RAM.` };
  return null;
}

async function setOverlayDimensions(expanded: boolean): Promise<void> {
  try {
    const { getCurrentWindow } = await import("@tauri-apps/api/window");
    const { LogicalSize } = await import("@tauri-apps/api/dpi");
    const win = getCurrentWindow();
    await win.setSize(new LogicalSize(560, expanded ? 572 : 56));
  } catch {
    /* browser / non-Tauri */
  }
}

const OVERLAY_THEMES = [
  "midnight",
  "paper",
  "slate",
  "ember",
  "graphite",
  "ocean",
  "forest",
  "dawn",
] as const;
export type OverlayThemeId = (typeof OVERLAY_THEMES)[number];

const THEME_LABELS: Record<OverlayThemeId, string> = {
  midnight: "Midnight",
  paper: "Paper",
  slate: "Slate",
  ember: "Ember",
  graphite: "Graphite",
  ocean: "Ocean",
  forest: "Forest",
  dawn: "Dawn",
};

function readStoredTheme(): OverlayThemeId {
  try {
    const raw = localStorage.getItem("deepsys_overlay_theme");
    if (raw && (OVERLAY_THEMES as readonly string[]).includes(raw)) {
      return raw as OverlayThemeId;
    }
  } catch {
    /* private mode / SSR */
  }
  return "midnight";
}

export function OverlayApp() {
  const [theme, setTheme] = useState<OverlayThemeId>(() => readStoredTheme());
  const [autostartSupported, setAutostartSupported] = useState(false);
  const [autostartOn, setAutostartOn] = useState(false);
  const [live, setLive] = useState(false);
  const [stats, setStats] = useState<SystemStats | null>(null);
  const [expanded, setExpanded] = useState(false);
  const [cpuHist, setCpuHist] = useState<number[]>([]);

  useEffect(() => {
    let ws: WebSocket | null = null;
    let stopped = false;

    const connect = () => {
      if (stopped) return;
      ws = new WebSocket(WS_URL);
      ws.onopen = () => setLive(true);
      ws.onclose = () => {
        setLive(false);
        if (!stopped) window.setTimeout(connect, 2000);
      };
      ws.onmessage = (ev) => {
        const text = typeof ev.data === "string" ? ev.data : "";
        try {
          const o = JSON.parse(text) as SystemStats;
          if (o.type !== "system_stats") return;
          setStats(o);
          setCpuHist((h) => {
            const n = [...h, o.cpu];
            return n.length > 48 ? n.slice(-48) : n;
          });
        } catch {
          /* ignore */
        }
      };
    };

    connect();
    return () => {
      stopped = true;
      ws?.close();
    };
  }, []);

  useEffect(() => {
    void setOverlayDimensions(expanded);
  }, [expanded]);

  useEffect(() => {
    try {
      localStorage.setItem("deepsys_overlay_theme", theme);
    } catch {
      /* ignore */
    }
  }, [theme]);

  useEffect(() => {
    let cancelled = false;
    void (async () => {
      try {
        const { isEnabled } = await import("@tauri-apps/plugin-autostart");
        const v = await isEnabled();
        if (!cancelled) {
          setAutostartSupported(true);
          setAutostartOn(v);
        }
      } catch {
        if (!cancelled) setAutostartSupported(false);
      }
    })();
    return () => {
      cancelled = true;
    };
  }, []);

  const memPct = useMemo(() => {
    if (!stats?.memory?.total) return 0;
    return (100 * stats.memory.used) / stats.memory.total;
  }, [stats]);

  const topProcesses = useMemo(() => {
    if (!stats?.processes?.length) return [];
    return [...stats.processes].sort((a, b) => b.cpu - a.cpu).slice(0, 6);
  }, [stats]);

  const pulseScale = useMemo(() => {
    const c = stats?.cpu ?? 0;
    return 1 + Math.min(0.55, c / 220);
  }, [stats]);

  const hint = stats ? bottleneckHint(stats) : null;
  const alert = stats ? alertBanner(stats) : null;

  const toggleExpand = useCallback(() => {
    setExpanded((e) => !e);
  }, []);

  const toggleAutostart = useCallback(async () => {
    try {
      const m = await import("@tauri-apps/plugin-autostart");
      if (await m.isEnabled()) {
        await m.disable();
        setAutostartOn(false);
      } else {
        await m.enable();
        setAutostartOn(true);
      }
    } catch {
      /* web dev / permission */
    }
  }, []);

  const dispHz = stats?.display?.valid ? stats.display.sync_refreshes_per_sec : null;
  const presents = stats?.display?.valid ? stats.display.presents_per_sec : null;

  return (
    <div className="overlay-root" data-theme={theme}>
      <div className="shell">
        <div className="top-strip" data-tauri-drag-region>
          <span className="brand">DeepSys</span>
          <div className="metrics-inline">
            <motion.span
              className="pulse-dot"
              animate={{ scale: pulseScale, opacity: 0.45 + (stats?.cpu ?? 0) / 200 }}
              transition={{ type: "spring", stiffness: 380, damping: 24 }}
            />
            <div className="metric">
              <label>CPU</label>
              <span>{stats ? `${stats.cpu.toFixed(0)}%` : "—"}</span>
            </div>
            <div className="metric">
              <label>RAM</label>
              <span>
                {stats ? `${formatShort(stats.memory.used)} / ${formatShort(stats.memory.total)}` : "—"}
              </span>
            </div>
            <div className="metric">
              <label>DISP</label>
              <span>
                {dispHz != null ? `${dispHz.toFixed(0)}/s` : presents != null ? `${presents.toFixed(0)}Hz*` : "—"}
              </span>
            </div>
            <div className="spark" aria-hidden>
              {cpuHist.slice(-14).map((v, i) => (
                <div key={i} className="spark-bar" style={{ height: `${Math.max(10, Math.min(100, v))}%` }} />
              ))}
            </div>
          </div>
          <span className={`status-pill ${live ? "live" : "err"}`}>{live ? "live" : "offline"}</span>
          <button
            type="button"
            className="expand-btn"
            onClick={(e) => {
              e.stopPropagation();
              toggleExpand();
            }}
          >
            {expanded ? "Less" : "More"}
          </button>
        </div>

        <AnimatePresence initial={false}>
          {expanded && (
            <motion.div
              className="expanded"
              initial={{ opacity: 0, height: 0 }}
              animate={{ opacity: 1, height: "auto" }}
              exit={{ opacity: 0, height: 0 }}
              transition={{ duration: 0.22, ease: [0.22, 1, 0.36, 1] }}
            >
              {stats ? (
                <>
                  {alert && (
                    <div className={`alert-row ${alert.kind === "danger" ? "danger" : ""}`}>{alert.msg}</div>
                  )}
                  {hint && !alert && <div className="alert-row">{hint}</div>}

                  <div className="grid-mini">
                    <div className="panel">
                      <h3>CPU</h3>
                      <div className="bar-track">
                        <div className="bar-fill" style={{ width: `${Math.min(100, stats.cpu)}%` }} />
                      </div>
                      <div className="stat-small">{stats.cpu.toFixed(1)}%</div>
                      <div className="heat-row">
                        {cpuHist.slice(-32).map((v, i) => (
                          <div
                            key={i}
                            className="heat-cell"
                            style={{
                              opacity: 0.25 + (v / 100) * 0.75,
                              height: `${Math.max(18, (v / 100) * 100)}%`,
                            }}
                          />
                        ))}
                      </div>
                    </div>
                    <div className="panel">
                      <h3>Memory</h3>
                      <div className="bar-track">
                        <div className="bar-fill" style={{ width: `${Math.min(100, memPct)}%` }} />
                      </div>
                      <div className="stat-small">
                        {formatShort(stats.memory.used)} used · {memPct.toFixed(0)}%
                      </div>
                    </div>
                  </div>

                  <div className="grid-mini">
                    <div className="panel">
                      <h3>Display timing</h3>
                      <div className="stat-small">
                        {stats.display?.valid ? (
                          <>
                            {stats.display.presents_per_sec.toFixed(1)} pres/s ·{" "}
                            {stats.display.sync_refreshes_per_sec.toFixed(1)} sync/s
                          </>
                        ) : (
                          "DXGI unavailable"
                        )}
                      </div>
                    </div>
                    <div className="panel">
                      <h3>Top CPU</h3>
                      <div className="process-lines">
                        {topProcesses.map((p) => (
                          <div key={p.pid}>
                            {(p.name || "").split("\\").pop()} · {p.cpu.toFixed(0)}%
                          </div>
                        ))}
                      </div>
                    </div>
                  </div>

                  <div className="panel">
                    <h3>File pulse (this process)</h3>
                    <div className="file-lines">
                      {stats.file_activity?.slice(-4).map((f, i) => (
                        <div key={`${f.path}-${i}`}>
                          {f.api} · {f.path.slice(-56)}
                        </div>
                      ))}
                      {!stats.file_activity?.length && <span>No recent CreateFile events.</span>}
                    </div>
                  </div>
                </>
              ) : (
                <div className="panel panel-waiting">
                  <p className="stat-small waiting-msg">Connect DeepSys (WebSocket) to see metrics.</p>
                </div>
              )}

              <div className="panel panel-appearance" onClick={(e) => e.stopPropagation()}>
                <h3>Appearance</h3>
                <div className="theme-chips" role="radiogroup" aria-label="Color theme">
                  {OVERLAY_THEMES.map((id) => (
                    <button
                      key={id}
                      type="button"
                      className={`theme-chip ${theme === id ? "active" : ""}`}
                      role="radio"
                      aria-checked={theme === id}
                      onClick={() => setTheme(id)}
                    >
                      {THEME_LABELS[id]}
                    </button>
                  ))}
                </div>
                {autostartSupported && (
                  <div className="startup-row">
                    <span className="startup-label">Start with Windows</span>
                    <button
                      type="button"
                      className={`startup-toggle ${autostartOn ? "on" : ""}`}
                      onClick={() => void toggleAutostart()}
                      aria-pressed={autostartOn}
                    >
                      {autostartOn ? "On" : "Off"}
                    </button>
                  </div>
                )}
              </div>
            </motion.div>
          )}
        </AnimatePresence>
      </div>
    </div>
  );
}
