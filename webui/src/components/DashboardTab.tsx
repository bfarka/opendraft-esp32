export function DashboardTab() {
  return (
    <div class="stack" role="tabpanel" id="panel-dashboard" aria-labelledby="tab-dashboard">
      <section class="card card-muted" aria-labelledby="fan-preview-heading">
        <div class="scan-header">
          <h2 id="fan-preview-heading" class="card-title">
            Fan Control
          </h2>
          <span class="badge">Coming Soon</span>
        </div>
        <p class="card-subtitle">
          AC TRIAC fan start/stop, Auto/Manual override, and HR curve tuning plug in here once
          features 002 &amp; 003 land.
        </p>
        <div class="preview-controls">
          <div>
            <div class="hint">Output Speed</div>
            <div class="preview-value">0%</div>
          </div>
          <button type="button" class="btn" disabled>
            Start Fan
          </button>
        </div>
      </section>

      <section class="card card-muted" aria-labelledby="hr-preview-heading">
        <div class="scan-header">
          <h2 id="hr-preview-heading" class="card-title">
            ANT+ Heart Rate
          </h2>
          <span class="badge">Coming Soon</span>
        </div>
        <p class="card-subtitle">
          Live BPM from the XIAO nRF52840 ANT+ receiver bridge and strap Device ID lock appear here
          once feature 001 lands.
        </p>
        <div class="preview-controls">
          <div>
            <div class="hint">Live BPM</div>
            <div class="preview-value">—</div>
          </div>
          <span class="badge">Bridge Offline</span>
        </div>
      </section>
    </div>
  );
}
