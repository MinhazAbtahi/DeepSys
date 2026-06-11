import { useEffect, useMemo, useRef, useState } from "react";
import {
  CartesianGrid,
  Line,
  LineChart,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from "recharts";

function resolveWsUrl(): string {
  const env = import.meta.env.VITE_WS_URL;
  if (typeof env === "string" && env.length > 0) return env;
  if (typeof window !== "undefined") {
    const { protocol, host } = window.location;
    if (protocol === "http:" || protocol === "https:")
      return `${protocol === "https:" ? "wss" : "ws"}://${host}/ws`;
  }
  return "ws://127.0.0.1:8765/ws";
}

const WS_URL = resolveWsUrl();

const MAX_CPU_POINTS = 90;

type MemoryBlock = { total: number; used: number; free: number };

type DiskVol = {
  mount: string;
  total: number;
  used: number;
  free: number;
  read: number;
  write: number;
  io_ok: boolean;
};

type NetIface = {
  index: number;
  name: string;
  ["in"]: number;
  ["out"]: number;
};

type ProcRow = {
  pid: number;
  name: string;
  cpu: number;
  memory: number;
};

type DisplayBlock = {
  valid: boolean;
  present_total: number;
  refresh_total: number;
  presents_per_sec: number;
  sync_refreshes_per_sec: number;
};

type FileActivityRow = {
  path: string;
  api: string;
};

export type SystemStats = {
  type: string;
  cpu: number;
  memory: MemoryBlock;
  disk: { volumes: DiskVol[] };
  network: { interfaces: NetIface[] };
  display?: DisplayBlock;
  file_activity?: FileActivityRow[];
  processes: ProcRow[];
};

function formatBytes(n: number): string {
  if (!Number.isFinite(n) || n < 0) return "—";
  if (n >= 1 << 30) return `${(n / (1 << 30)).toFixed(2)} GiB`;
  if (n >= 1 << 20) return `${(n / (1 << 20)).toFixed(1)} MiB`;
  if (n >= 1 << 10) return `${(n / (1 << 10)).toFixed(1)} KiB`;
  return `${Math.round(n)} B`;
}

function parseStats(raw: string): SystemStats | null {
  try {
    const o = JSON.parse(raw) as unknown;
    if (!o || typeof o !== "object") return null;
    const s = o as Record<string, unknown>;
    if (s.type !== "system_stats") return null;
    return o as SystemStats;
  } catch {
    return null;
  }
}

export function App() {
  const [status, setStatus] = useState<"idle" | "connecting" | "live" | "error">("idle");
  const [errMsg, setErrMsg] = useState<string>("");
  const [tick, setTick] = useState(0);
  const [stats, setStats] = useState<SystemStats | null>(null);
  const [cpuSeries, setCpuSeries] = useState<{ tick: number; cpu: number }[]>([]);
  const seq = useRef(0);

  useEffect(() => {
    setStatus("connecting");
    let ws: WebSocket | null = null;
    let stopped = false;

    const connect = () => {
      if (stopped) return;
      ws = new WebSocket(WS_URL);

      ws.onopen = () => {
        setStatus("live");
        setErrMsg("");
      };

      ws.onmessage = (ev) => {
        const text = typeof ev.data === "string" ? ev.data : "";
        const parsed = parseStats(text);
        if (!parsed) return;
        seq.current += 1;
        const t = seq.current;
        setTick(t);
        setStats(parsed);
        setCpuSeries((prev) => {
          const next = [...prev, { tick: t, cpu: parsed.cpu }];
          return next.length > MAX_CPU_POINTS ? next.slice(-MAX_CPU_POINTS) : next;
        });
      };

      ws.onerror = () => {
        setStatus("error");
        setErrMsg(`Cannot reach ${WS_URL}. Is deepsys.exe running?`);
      };

      ws.onclose = () => {
        if (stopped) return;
        setStatus("error");
        setErrMsg(`Disconnected from ${WS_URL}. Retrying…`);
        window.setTimeout(connect, 2000);
      };
    };

    connect();

    return () => {
      stopped = true;
      ws?.close();
    };
  }, []);

  const memPct = useMemo(() => {
    if (!stats?.memory?.total) return 0;
    return (100 * stats.memory.used) / stats.memory.total;
  }, [stats]);

  const topProcs = useMemo(() => {
    if (!stats?.processes?.length) return [];
    return [...stats.processes].sort((a, b) => b.cpu - a.cpu).slice(0, 20);
  }, [stats]);

  return (
    <div className="app">
      <header className="hdr">
        <h1>DeepSys</h1>
        <div className="meta">
          <span className={`pill pill-${status}`}>{status}</span>
          <span className="muted">{WS_URL}</span>
          {tick > 0 && <span className="muted">tick #{tick}</span>}
        </div>
      </header>

      {errMsg && <div className="banner">{errMsg}</div>}

      <section className="grid">
        <div className="card chart-card">
          <h2>CPU %</h2>
          <div className="chart-wrap">
            <ResponsiveContainer width="100%" height={220}>
              <LineChart data={cpuSeries} margin={{ top: 8, right: 16, left: 0, bottom: 0 }}>
                <CartesianGrid strokeDasharray="3 3" stroke="#333" />
                <XAxis dataKey="tick" hide />
                <YAxis domain={[0, "auto"]} width={40} stroke="#888" />
                <Tooltip
                  contentStyle={{ background: "#111", border: "1px solid #333" }}
                  formatter={(v: number) => [`${v.toFixed(1)}%`, "CPU"]}
                />
                <Line type="monotone" dataKey="cpu" stroke="#6cf" strokeWidth={2} dot={false} isAnimationActive={false} />
              </LineChart>
            </ResponsiveContainer>
          </div>
          {stats && <div className="big-num">{stats.cpu.toFixed(1)}%</div>}
        </div>

        <div className="card">
          <h2>Memory</h2>
          {stats && (
            <>
              <div className="mem-bar-outer">
                <div className="mem-bar-inner" style={{ width: `${Math.min(100, memPct)}%` }} />
              </div>
              <p className="stat-line">
                Used <strong>{formatBytes(stats.memory.used)}</strong> / {formatBytes(stats.memory.total)}
              </p>
              <p className="stat-line muted">Free {formatBytes(stats.memory.free)}</p>
            </>
          )}
          {!stats && <p className="muted">Waiting for data…</p>}
        </div>
      </section>

      <section className="grid grid-2">
        <div className="card table-card">
          <h2>Disk volumes</h2>
          <div className="table-scroll">
            <table>
              <thead>
                <tr>
                  <th>Mount</th>
                  <th>Used</th>
                  <th>Free</th>
                  <th>I/O</th>
                </tr>
              </thead>
              <tbody>
                {stats?.disk?.volumes?.map((v) => (
                  <tr key={v.mount}>
                    <td>{v.mount}</td>
                    <td>{formatBytes(v.used)}</td>
                    <td>{formatBytes(v.free)}</td>
                    <td>{v.io_ok ? "ok" : "n/a"}</td>
                  </tr>
                ))}
              </tbody>
            </table>
            {!stats?.disk?.volumes?.length && <p className="muted pad">No volumes yet.</p>}
          </div>
        </div>

        <div className="card table-card">
          <h2>Network interfaces</h2>
          <div className="table-scroll">
            <table>
              <thead>
                <tr>
                  <th>Name</th>
                  <th>In</th>
                  <th>Out</th>
                </tr>
              </thead>
              <tbody>
                {stats?.network?.interfaces?.slice(0, 24).map((n) => (
                  <tr key={`${n.index}-${n.name}`}>
                    <td className="cell-ellipsis" title={n.name}>
                      {n.name || `#${n.index}`}
                    </td>
                    <td>{formatBytes(n["in"])}</td>
                    <td>{formatBytes(n["out"])}</td>
                  </tr>
                ))}
              </tbody>
            </table>
            {!stats?.network?.interfaces?.length && <p className="muted pad">No interfaces yet.</p>}
          </div>
        </div>
      </section>

      <section className="grid grid-2">
        <div className="card">
          <h2>Display timing (DXGI)</h2>
          {stats?.display?.valid ? (
            <>
              <p className="stat-line">
                Presents/s <strong>{stats.display.presents_per_sec.toFixed(1)}</strong>
              </p>
              <p className="stat-line">
                Sync refreshes/s <strong>{stats.display.sync_refreshes_per_sec.toFixed(1)}</strong>
              </p>
              <p className="stat-line muted">
                Totals: present {stats.display.present_total} · refresh {stats.display.refresh_total}
              </p>
              <p className="muted small-note">
                Desktop compositor / output counters — not per-application FPS. Compare to PresentMon for game-specific
                metrics.
              </p>
            </>
          ) : (
            <p className="muted">No DXGI output stats (headless or DXGI init failed).</p>
          )}
        </div>

        <div className="card table-card">
          <h2>File hooks (CreateFile in DeepSys)</h2>
          <div className="table-scroll">
            <table>
              <thead>
                <tr>
                  <th>API</th>
                  <th>Path</th>
                </tr>
              </thead>
              <tbody>
                {stats?.file_activity?.slice(-24).map((f, i) => (
                  <tr key={`${f.path}-${i}`}>
                    <td>{f.api}</td>
                    <td className="cell-ellipsis" title={f.path}>
                      {f.path}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
            {!stats?.file_activity?.length && (
              <p className="muted pad">No hooked opens yet (hooks only see CreateFile from this process).</p>
            )}
          </div>
        </div>
      </section>

      <section className="card table-card">
        <h2>Processes (top CPU)</h2>
        <div className="table-scroll tall">
          <table>
            <thead>
              <tr>
                <th>PID</th>
                <th>Name</th>
                <th>CPU %</th>
                <th>Memory</th>
              </tr>
            </thead>
            <tbody>
              {topProcs.map((p, i) => (
                <tr key={`${p.pid}-${i}`}>
                  <td>{p.pid}</td>
                  <td className="cell-ellipsis" title={p.name}>
                    {p.name}
                  </td>
                  <td>{p.cpu.toFixed(1)}</td>
                  <td>{formatBytes(p.memory)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </section>
    </div>
  );
}
