<template>
  <section class="card my-4" aria-labelledby="stream-diagnostics">
    <div class="card-body">
      <div class="d-flex align-items-center justify-content-between flex-wrap gap-2 mb-2">
        <h2 id="stream-diagnostics" class="mb-0">{{ $t('stream_diagnostics.title') }}</h2>
        <a v-if="session" class="btn btn-outline-secondary" href="./api/stream-diagnostics/export" download>
          <Download :size="17" class="icon" /> {{ $t('stream_diagnostics.download') }}
        </a>
      </div>
      <p>{{ $t('stream_diagnostics.description') }}</p>
      <div v-if="failed" class="alert alert-warning" role="status">
        {{ $t('stream_diagnostics.refresh_error') }}
        <button class="btn btn-link" type="button" @click="refresh">{{ $t('stream_diagnostics.retry') }}</button>
      </div>
      <p v-if="!snapshot && !failed" role="status">{{ $t('_common.loading') }}</p>
      <p v-if="snapshot && !session" class="text-muted mb-0">{{ $t('stream_diagnostics.no_sessions') }}</p>
      <template v-if="session">
        <div class="d-flex flex-wrap align-items-end gap-3 mb-3">
          <label>
            <span class="form-label d-block">{{ $t('stream_diagnostics.session') }}</span>
            <select class="form-select" :value="session.session_id" @change="selectSession($event.target.value)">
              <option v-for="item in sessions" :key="item.session_id" :value="item.session_id">
                #{{ item.session_id }} · {{ utc(item.started_at_unix_ms, true) }} UTC ·
                {{ $t(item.active ? 'stream_diagnostics.active' : 'stream_diagnostics.ended') }}
              </option>
            </select>
          </label>
          <label v-if="historyMode">
            <span class="form-label d-block">{{ $t('stream_diagnostics.event_time') }}</span>
            <input type="time" step="1" class="form-control" v-model="eventTime">
          </label>
          <label v-else-if="windows.length">
            <span class="form-label d-block">{{ $t('stream_diagnostics.window') }}</span>
            <select class="form-select" v-model="selectedWindow">
              <option value="">{{ $t('stream_diagnostics.latest') }}</option>
              <option v-for="item in windows" :key="item.start_unix_ms" :value="item.start_unix_ms">
                {{ utc(item.start_unix_ms) }} – {{ utc(item.end_unix_ms) }}
              </option>
            </select>
          </label>
          <button class="btn btn-outline-secondary" type="button" :disabled="!!request" @click="toggleHistory">
            {{ $t(historyMode ? 'stream_diagnostics.resume_live' : 'stream_diagnostics.review_history') }}
          </button>
          <span class="pb-2">{{ session.width }} × {{ session.height }} · {{ session.negotiated_fps }} FPS</span>
        </div>
        <section v-if="windowData" class="border rounded p-3 mb-3">
          <h3 class="h6">{{ $t('stream_diagnostics.client_title') }}</h3>
          <p v-if="!clientSample" class="mb-0 text-muted">{{ $t('stream_diagnostics.client_missing') }}</p>
          <p v-else-if="clientStale" class="mb-0 text-warning">{{ $t('stream_diagnostics.client_stale') }}</p>
          <template v-else>
            <div class="row row-cols-2 row-cols-md-4 g-2">
              <div v-for="[name, unit] in clientFields" :key="name" class="col">
                <div class="small text-muted">{{ $t('stream_diagnostics.client_' + name) }}</div>
                <strong>{{ clientValue(name, unit) }}</strong>
              </div>
            </div>
            <p class="small text-muted mt-2 mb-0">{{ $t('stream_diagnostics.client_time', {
              time: utc(clientSample.received_unix_ms, false, true), duration: clientSample.window_ms,
              age: clientSample.sample_age_ms ?? '—',
            }) }}</p>
          </template>
        </section>
        <p v-if="!windowData" class="text-muted">{{ $t(historyMode && eventTime ? 'stream_diagnostics.no_matching_time' : 'stream_diagnostics.no_samples') }}</p>
        <template v-else>
          <div class="table-responsive">
            <table class="table table-sm align-middle">
              <caption class="caption-top">{{ utc(windowData.start_unix_ms, true) }} – {{ utc(windowData.end_unix_ms) }} UTC</caption>
              <thead><tr>
                <th scope="col">{{ $t('stream_diagnostics.stage') }}</th>
                <th scope="col">{{ $t('stream_diagnostics.samples') }}</th>
                <th scope="col">P95 (ms)</th>
                <th scope="col">{{ $t('stream_diagnostics.peak') }}</th>
                <th scope="col">{{ $t('stream_diagnostics.peak_time') }}</th>
              </tr></thead>
              <tbody>
                <tr v-for="stage in stages" :key="stage">
                  <th scope="row">{{ $t('stream_diagnostics.' + stage) }}</th>
                  <td>{{ windowData[stage].samples }}</td>
                  <td>{{ ms(windowData[stage].p95_ms) }}</td>
                  <td>{{ ms(windowData[stage].max_ms) }}</td>
                  <td>{{ utc(windowData[stage].max_at_unix_ms, false, true) }}</td>
                </tr>
              </tbody>
            </table>
          </div>
          <p class="mb-1">{{ $t('stream_diagnostics.host_counts', {
            encoded: windowData.encoded_frames, encoderErrors: windowData.encode_failed_frames,
            sent: windowData.send_completed_frames, sendErrors: windowData.send_failed_frames, dropped: windowData.queue_dropped_frames,
          }) }}</p>
          <p v-if="windowData.client_fec_reported_blocks" class="mb-1">
            {{ $t('stream_diagnostics.fec_counts', {
              blocks: windowData.client_fec_reported_blocks, missing: windowData.client_fec_missing_data_packets,
              insufficient: windowData.client_fec_insufficient_shard_blocks,
            }) }}
          </p>
          <p v-else class="mb-1">{{ $t('stream_diagnostics.no_feedback') }}</p>
          <p v-if="windowData.control_rtt?.samples" class="mb-1">{{ $t('stream_diagnostics.control_rtt', {
            avg: ms(windowData.control_rtt.avg_ms), max: ms(windowData.control_rtt.max_ms),
          }) }}</p>
          <ul class="mb-0">
            <li v-for="hint in hints" :key="hint">{{ $t('stream_diagnostics.' + hint) }}</li>
          </ul>
        </template>
      </template>
    </div>
  </section>
</template>

<script>
import { Download } from '@lucide/vue'

const stages = ['capture_to_encode', 'encode_to_dequeue', 'dequeue_to_send']

export default {
  components: { Download },
  data() {
    return {
      stages, snapshot: null, failed: false, selectedSession: '', selectedWindow: '',
      clientFields: [
        ['loss_percent', '%'], ['received_fps', ' FPS'], ['rendered_fps', ' FPS'], ['decode_ms', ' ms'],
        ['rtt_ms', ' ms'], ['jitter_ms', ' ms'], ['max_consecutive_lost', ''], ['max_render_gap_ms', ' ms'],
      ],
      historyMode: false, eventTime: '',
      timer: null, request: null, stopped: false,
    }
  },
  computed: {
    sessions() {
      return [...(this.snapshot?.sessions || [])].sort((a, b) =>
        Number(b.active) - Number(a.active) || b.started_at_unix_ms - a.started_at_unix_ms)
    },
    session() {
      return this.sessions.find(s => String(s.session_id) === this.selectedSession) || this.sessions[0]
    },
    windows() {
      return [...(this.session?.windows || [])].reverse()
    },
    windowData() {
      if (this.historyMode && this.eventTime) {
        const [hour, minute, second = 0] = this.eventTime.split(':').map(Number)
        const target = (hour * 3600 + minute * 60 + second) * 1000
        const day = 24 * 3600 * 1000
        return this.windows.find(w => {
          // The retained hour can cross midnight. Match the second even if the window begins partway through it.
          const delta = (target - Math.floor(w.start_unix_ms / 1000) * 1000 % day + day) % day
          return delta < w.end_unix_ms - w.start_unix_ms
        })
      }
      return this.windows.find(w => w.start_unix_ms === this.selectedWindow) || this.windows[0]
    },
    clientLive() {
      return this.session?.active && !this.historyMode && this.selectedWindow === ''
    },
    clientSample() {
      // A host window may have just rolled over before the next phone sample.
      const block = this.clientLive ? this.windows.find(w => w.client_samples?.length) : this.windowData
      return block?.client_samples?.at(-1)
    },
    clientStale() {
      const sample = this.clientSample
      if (!sample) return false
      const elapsed = this.clientLive ? this.snapshot.generated_at_unix_ms - sample.received_unix_ms : 0
      // sample_age_ms measures time since the last incoming frame, even during a live stall.
      return (this.clientLive && this.failed) || elapsed > 3000
    },
    hints() {
      const w = this.windowData
      const budget = 1000 / this.session.negotiated_fps
      const slow = s => s.samples > 0 && (s.p95_ms >= budget || s.max_ms >= 2 * budget)
      const hints = []
      if (w.encode_failed_frames || slow(w.capture_to_encode)) hints.push('check_encoder')
      if (w.queue_dropped_frames || slow(w.encode_to_dequeue)) hints.push('check_queue')
      if (w.send_failed_frames || slow(w.dequeue_to_send)) hints.push('check_send')
      if (w.client_fec_missing_data_packets > 0) hints.push('check_network')
      hints.push('compare_client')
      return hints
    },
  },
  mounted() {
    document.addEventListener('visibilitychange', this.onVisibility)
    this.onVisibility()
  },
  beforeUnmount() {
    this.stopped = true
    clearTimeout(this.timer)
    this.request?.abort()
    document.removeEventListener('visibilitychange', this.onVisibility)
  },
  methods: {
    /** @brief Preserve hundredths of a percent so a small loss never appears as zero. */
    clientValue(name, unit) {
      const value = this.clientSample[name]
      if (!Number.isFinite(value)) return '—'
      return (unit === '%' ? value.toFixed(2) : unit ? this.ms(value) : String(value)) + unit
    },
    /** @brief Format null samples distinctly from a measured zero. */
    ms(value) { return Number.isFinite(value) ? value.toFixed(1) : '—' },
    /** @brief Show host wall-clock time without applying the browser's time zone. */
    utc(value, date = false, precise = false) {
      if (!Number.isFinite(value)) return '—'
      const stamp = new Date(value).toISOString()
      return stamp.slice(date ? 0 : 11, precise ? 23 : 19).replace('T', ' ')
    },
    /** @brief Changing sessions returns the window picker to the latest sample. */
    selectSession(id) {
      this.selectedSession = id
      this.selectedWindow = ''
      this.eventTime = ''
    },
    /** @brief Freeze a full snapshot for time lookup, or return to the polling view. */
    async toggleHistory() {
      if (this.request) return
      this.historyMode = !this.historyMode
      this.eventTime = ''
      this.selectedWindow = ''
      await this.refresh()
    },
    /** @brief Refresh immediately when the administrator returns to the page. */
    onVisibility() {
      clearTimeout(this.timer)
      if (!document.hidden && !this.historyMode) this.refresh()
    },
    /** @brief Poll one snapshot at a time and keep the last successful view on a transient error. */
    async refresh() {
      if (this.stopped || this.request) return
      clearTimeout(this.timer)
      this.request = new AbortController()
      try {
        const path = this.historyMode ? './api/stream-diagnostics/export' : './api/stream-diagnostics'
        const result = await fetch(path, { cache: 'no-store', signal: this.request.signal })
        if (!result.ok) throw new Error('Stream diagnostics request failed')
        const snapshot = await result.json()
        if (!Array.isArray(snapshot.sessions)) throw new Error('Unexpected stream diagnostics response')
        if (this.stopped) return
        const previousSession = this.session?.session_id
        this.snapshot = snapshot
        this.failed = false
        if (this.session?.session_id !== previousSession || !this.windows.some(w => w.start_unix_ms === this.selectedWindow)) {
          this.selectedWindow = ''
        }
      } catch {
        if (!this.stopped) this.failed = true
      } finally {
        this.request = null
        if (!this.stopped && !document.hidden && !this.historyMode) this.timer = setTimeout(this.refresh, this.session?.active ? 1000 : 5000)
      }
    },
  },
}
</script>
