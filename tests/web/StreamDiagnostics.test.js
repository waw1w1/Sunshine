import { mount, flushPromises } from '@vue/test-utils'
import { afterEach, describe, expect, it, vi } from 'vitest'
import StreamDiagnostics from '../../src_assets/common/assets/web/StreamDiagnostics.vue'
import en from '../../src_assets/common/assets/web/public/assets/locale/en.json'

const at = Date.UTC(2026, 0, 1, 8, 0, 0)
const emptyTiming = { samples: 0, p95_ms: null, max_ms: null, max_at_unix_ms: null }
const timing = { samples: 50, p95_ms: 3, max_ms: 4.5, max_at_unix_ms: at + 55 }
function windowAt(time, overrides = {}) {
  return {
    start_unix_ms: time, end_unix_ms: time + 5000, encoded_frames: 50, encode_failed_frames: 0,
    send_completed_frames: 50, send_failed_frames: 0, queue_dropped_frames: 0, client_fec_reported_blocks: 0,
    capture_to_encode: timing, encode_to_dequeue: timing, dequeue_to_send: timing,
    ...overrides,
  }
}
function session(id, active, windows) {
  return { session_id: id, started_at_unix_ms: at - 1000, active, width: 1920, height: 1080, negotiated_fps: 60, windows }
}
const ok = sessions => ({ ok: true, json: async () => ({ sessions }) })
let wrapper
async function show(fetch) {
  vi.stubGlobal('fetch', fetch)
  vi.spyOn(document, 'hidden', 'get').mockReturnValue(false)
  wrapper = mount(StreamDiagnostics, { global: { mocks: {
    $t(key, params = {}) {
      const [group, item] = key.split('.')
      return en[group][item].replace(/\{(\w+)\}/g, (_, k) => params[k])
    },
  } } })
  await flushPromises()
}
afterEach(() => {
  wrapper?.unmount()
  wrapper = null
  vi.restoreAllMocks()
  vi.unstubAllGlobals()
  vi.useRealTimers()
})
describe('stream diagnostics', () => {
  it('shows fresh client values across a boundary and hides stale values', async () => {
    const sample = { received_unix_ms: at + 4900, sample_age_ms: 200, window_ms: 1000, loss_percent: 0.01,
      received_fps: 119, rendered_fps: 112.5, jitter_ms: null, max_consecutive_lost: 3 }
    const windows = [windowAt(at, { client_samples: [sample] }), windowAt(at + 5000)]
    const result = time => ({ ok: true, json: async () => ({ generated_at_unix_ms: at + time, sessions: [session(1, true, windows)] }) })
    await show(vi.fn().mockResolvedValueOnce(result(5100)).mockResolvedValue(result(8000)))
    expect(wrapper.text()).toContain('0.01%')
    expect(wrapper.text()).toContain('112.5 FPS')
    expect(wrapper.text()).toContain('Jitter—')
    await wrapper.vm.refresh()
    expect(wrapper.text()).toContain('out of date')
    expect(wrapper.text()).not.toContain('0.01%')
    await wrapper.findAll('select')[1].setValue(String(at))
    expect(wrapper.text()).toContain('0.01%')
    await wrapper.findAll('select')[1].setValue(String(at + 5000))
    expect(wrapper.text()).toContain('Frame loss is unknown')
  })
  it('keeps a fresh stall report visible even if the last frame was several seconds ago', async () => {
    const sample = { received_unix_ms: at, sample_age_ms: 5500, max_render_gap_ms: 5520, loss_percent: null, received_fps: 0 }
    await show(vi.fn().mockResolvedValue({ ok: true, json: async () => ({
      generated_at_unix_ms: at + 500, sessions: [session(1, true, [windowAt(at, { client_samples: [sample] })])],
    }) }))
    expect(wrapper.text()).toContain('5520.0 ms')
    expect(wrapper.text()).toContain('0.0 FPS')
    expect(wrapper.text()).not.toContain('0.00%')
  })
  it('shows the latest active session and an older ended session without mixing measurements', async () => {
    await show(vi.fn().mockResolvedValue(ok([
      session(1, false, [windowAt(at)]),
      session(2, true, [windowAt(at), windowAt(at + 5000, {
        capture_to_encode: emptyTiming, client_fec_reported_blocks: 3,
        client_fec_missing_data_packets: 5, client_fec_insufficient_shard_blocks: 1,
        control_rtt: {samples: 2, avg_ms: 7, max_ms: 10},
      })]),
    ])))
    expect(wrapper.get('select').element.value).toBe('2')
    expect(wrapper.get('caption').text()).toContain('08:00:05')
    expect(wrapper.get('tbody tr').text()).toContain('—')
    expect(wrapper.text()).toContain('Client FEC block reports 3')
    expect(wrapper.text()).toContain('Average 7.0')
    expect(wrapper.get('a[download]').attributes('href')).toBe('./api/stream-diagnostics/export')

    await wrapper.findAll('select')[1].setValue(String(at))
    expect(wrapper.get('caption').text()).toContain('08:00:00')
    expect(wrapper.text()).toContain('Packet loss is unknown')
    await wrapper.get('select').setValue('1')
    expect(wrapper.findAll('select')[1].element.value).toBe('')
    expect(wrapper.text()).not.toContain('Client FEC block reports 3')
  })
  it('identifies host stage overruns using the negotiated frame budget', async () => {
    await show(vi.fn().mockResolvedValue(ok([session(3, true, [windowAt(at, {
      encode_to_dequeue: { ...timing, p95_ms: 22, max_ms: 26 },
      dequeue_to_send: { ...timing, max_ms: 35 },
      encode_failed_frames: 1,
    })])])))
    expect(wrapper.text()).toContain('Host capture or encoding')
    expect(wrapper.text()).toContain('The host send queue backed up')
    expect(wrapper.text()).toContain('includes packet pacing')
    expect(wrapper.text()).not.toContain('Moonlight reported missing')
  })
  it('flags host queue overflow even when surviving frames left the queue quickly', async () => {
    await show(vi.fn().mockResolvedValue(ok([session(3, true, [windowAt(at, { queue_dropped_frames: 32 })])])))
    expect(wrapper.text()).toContain('Dropped from the host send queue 32')
    expect(wrapper.text()).toContain('The host send queue backed up')
    expect(wrapper.text()).not.toContain('Moonlight reported missing')
  })
  it('keeps a report with zero missing data distinct from a loss indication', async () => {
    await show(vi.fn().mockResolvedValue(ok([session(3, true, [windowAt(at, {
      client_fec_reported_blocks: 1, client_fec_missing_data_packets: 0, client_fec_insufficient_shard_blocks: 0,
    })])])))
    expect(wrapper.text()).toContain('Missing data packets in these reports 0')
    expect(wrapper.text()).not.toContain('Moonlight reported missing')
  })
  it('distinguishes an empty session, an idle host, and a failed refresh', async () => {
    const fetch = vi.fn().mockResolvedValueOnce(ok([])).mockResolvedValueOnce(ok([session(7, true, [])]))
      .mockRejectedValueOnce(new Error('offline')).mockResolvedValueOnce(ok([]))
    await show(fetch)
    expect(wrapper.text()).toContain('Start a Moonlight stream')
    await wrapper.vm.refresh()
    expect(wrapper.text()).toContain('Waiting for measurements')
    await wrapper.vm.refresh()
    expect(wrapper.text()).toContain('Previously loaded values')
    expect(wrapper.find('select').exists()).toBe(true)
    await wrapper.get('button').trigger('click')
    await flushPromises()
    expect(wrapper.find('.alert').exists()).toBe(false)
    expect(wrapper.find('a[download]').exists()).toBe(false)
  })
  it('stops polling when hidden or unmounted and updates immediately when visible', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] })
    const fetch = vi.fn().mockResolvedValue(ok([]))
    await show(fetch)
    const hide = vi.spyOn(document, 'hidden', 'get').mockReturnValue(true)
    document.dispatchEvent(new Event('visibilitychange'))
    await vi.advanceTimersByTimeAsync(5000)
    expect(fetch).toHaveBeenCalledTimes(1)
    hide.mockReturnValue(false)
    document.dispatchEvent(new Event('visibilitychange'))
    await flushPromises()
    expect(fetch).toHaveBeenCalledTimes(2)
    wrapper.unmount()
    wrapper = null
    await vi.advanceTimersByTimeAsync(10000)
    expect(fetch).toHaveBeenCalledTimes(2)
  })
  it('reviews an older UTC event across midnight and resumes the live API', async () => {
    const midnight = Date.UTC(2026, 0, 2)
    const recent = [windowAt(midnight + 60_000)]
    const prior = windowAt(midnight - 1750, { queue_dropped_frames: 12 })
    const fetch = vi.fn().mockResolvedValueOnce(ok([session(1, false, recent)]))
      .mockResolvedValueOnce(ok([session(1, false, [prior, ...recent])]))
      .mockResolvedValueOnce(ok([session(1, false, recent)]))
    await show(fetch)
    await wrapper.get('button').trigger('click')
    await flushPromises()
    expect(fetch.mock.calls[1][0]).toBe('./api/stream-diagnostics/export')
    await wrapper.get('input[type=time]').setValue('00:00:01')
    expect(wrapper.text()).toContain('Dropped from the host send queue 12')
    await wrapper.get('input[type=time]').setValue('05:00:00')
    expect(wrapper.text()).toContain('No measurements cover')
    await wrapper.get('button').trigger('click')
    await flushPromises()
    expect(fetch.mock.calls[2][0]).toBe('./api/stream-diagnostics')
    expect(wrapper.find('input[type=time]').exists()).toBe(false)
  })
})
