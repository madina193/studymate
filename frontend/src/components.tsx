import type { ReactNode } from 'react';

export function StatCard(props: {
  label: string;
  value: ReactNode;
  sub?: string;
  tone?: 'accent' | 'warn' | 'ok';
}) {
  return (
    <div className={`card stat-card ${props.tone ?? ''}`}>
      <div className="label">{props.label}</div>
      <div className="value">{props.value}</div>
      {props.sub ? <div className="sub">{props.sub}</div> : null}
    </div>
  );
}

export function ProgressBar({ value }: { value: number }) {
  return (
    <div className="progress-track">
      <div className="progress-fill" style={{ width: `${Math.max(0, Math.min(100, value))}%` }} />
    </div>
  );
}

export function BarChart({
  data,
  height = 150,
}: {
  data: { label: string; value: number; title?: string }[];
  height?: number;
}) {
  const max = Math.max(1, ...data.map((d) => d.value));
  return (
    <div className="bars" style={{ height }}>
      {data.map((d, i) => (
        <div
          key={i}
          className="bar"
          title={d.title ?? `${d.label}: ${d.value}`}
          style={{ height: `${Math.max(3, (d.value / max) * 100)}%` }}
        >
          <span>{d.label}</span>
        </div>
      ))}
    </div>
  );
}

export function DonutChart({
  items,
  centerLabel,
  centerValue,
}: {
  items: { label: string; value: number; color: string }[];
  centerLabel: string;
  centerValue: string;
}) {
  const total = items.reduce((sum, i) => sum + i.value, 0) || 1;
  let acc = 0;
  const stops = items
    .map((item) => {
      const from = (acc / total) * 100;
      acc += item.value;
      const to = (acc / total) * 100;
      return `${item.color} ${from}% ${to}%`;
    })
    .join(', ');

  return (
    <div className="donut">
      <div className="donut-shape" style={{ background: `conic-gradient(${stops})` }}>
        <div
          style={{
            position: 'absolute',
            inset: 0,
            display: 'grid',
            placeItems: 'center',
            zIndex: 1,
            textAlign: 'center',
          }}
        >
          <div>
            <div style={{ fontSize: 22, fontWeight: 700 }}>{centerValue}</div>
            <div className="muted small">{centerLabel}</div>
          </div>
        </div>
      </div>
      <div className="donut-legend">
        {items.map((item) => (
          <div className="row" key={item.label}>
            <span className="dot" style={{ background: item.color }} />
            <span>
              {item.label} — <b>{item.value}</b>
            </span>
          </div>
        ))}
      </div>
    </div>
  );
}