import { loadPage, getStrings } from '../pageLoader.js'
import utils from '../utils.js'
import { exec, fullScreen, toast } from '../../kernelsu.js'

const CUSTOM_HIDING_CONFIG_PATH = '/data/adb/modules/rezygisk/custom_hiding.conf'
const CUSTOM_HIDING_UAPI_STATUS_PATH = '/data/adb/rezygisk/uapi.status'
const CUSTOM_HIDING_CRASH_GUARD_STATE_PATH = '/data/adb/rezygisk/crash_guard.state'
const CUSTOM_HIDING_CRASH_GUARD_STATUS_PATH = '/data/adb/rezygisk/crash_guard.status'
const CUSTOM_HIDING_BUGREPORT_PATH = '/data/adb/modules/rezygisk/bugreport.sh'
const CUSTOM_HIDING_MAX_TARGET_UIDS = 64
const CUSTOM_HIDING_POLICIES = ['none', 'mount', 'deny', 'full']

let customHidingStrings = null
let customHidingBugreportRunning = false

function _writeState(ConfigState) {
  return localStorage.setItem('/ReZygisk/webui_config', JSON.stringify(ConfigState))
}

function _defaultCustomHidingState() {
  return {
    enabled: false,
    target_uids: [],
    hide_policy: 'none',
    mount_namespace_cleanup: false,
    deny_unmount: false,
    crash_guard: false,
    release_silent_logs: false
  }
}

function _parseCustomHidingBool(value) {
  const normalized = String(value).trim().toLowerCase()
  if (['1', 'true', 'yes', 'on'].includes(normalized)) return true
  if (['0', 'false', 'no', 'off'].includes(normalized)) return false

  return null
}

function _parseCustomHidingTargetUids(value) {
  const tokens = String(value).split(/[\s,]+/).filter((token) => token.length > 0)
  if (tokens.length > CUSTOM_HIDING_MAX_TARGET_UIDS) return { ok: false, error: 'too_many' }

  const uids = []
  for (const token of tokens) {
    if (token.length > 10 || !/^[0-9]+$/.test(token)) return { ok: false, error: 'invalid' }

    const numeric = Number(token)
    if (!Number.isInteger(numeric) || numeric < 0 || numeric > 0xFFFFFFFF) {
      return { ok: false, error: 'invalid' }
    }

    uids.push(String(numeric))
  }

  return { ok: true, uids }
}

function _parseCustomHidingConfig(text) {
  const state = _defaultCustomHidingState()
  const warnings = []

  for (const rawLine of String(text).split(/\r?\n/)) {
    const line = rawLine.split('#')[0].trim()
    if (line.length === 0) continue

    const separator = line.indexOf('=')
    if (separator === -1) {
      warnings.push(rawLine)

      continue
    }

    const key = line.slice(0, separator).trim()
    const value = line.slice(separator + 1).trim()

    switch (key) {
      case 'enabled':
      case 'mount_namespace_cleanup':
      case 'deny_unmount':
      case 'crash_guard':
      case 'release_silent_logs': {
        const parsed = _parseCustomHidingBool(value)
        if (parsed === null) {
          warnings.push(`${key}=${value}`)
        } else {
          state[key] = parsed
        }

        break
      }
      case 'hide_policy':
        if (CUSTOM_HIDING_POLICIES.includes(value)) {
          state.hide_policy = value
        } else {
          warnings.push(`${key}=${value}`)
        }

        break
      case 'target_uids': {
        const parsed = _parseCustomHidingTargetUids(value)
        if (parsed.ok) {
          state.target_uids = parsed.uids
        } else {
          warnings.push(`${key}=${value}`)
        }

        break
      }
      default:
        break
    }
  }

  return { state, warnings }
}

function _buildCustomHidingConfig(state) {
  return [
    '# Custom hiding configuration (written by ReZygisk WebUI).',
    '# Read once at daemon startup; restart the module or reboot after editing.',
    `enabled=${state.enabled ? 1 : 0}`,
    `target_uids=${state.target_uids.join(',')}`,
    `hide_policy=${state.hide_policy}`,
    `mount_namespace_cleanup=${state.mount_namespace_cleanup ? 1 : 0}`,
    `deny_unmount=${state.deny_unmount ? 1 : 0}`,
    `crash_guard=${state.crash_guard ? 1 : 0}`,
    `release_silent_logs=${state.release_silent_logs ? 1 : 0}`
  ].join('\n') + '\n'
}

function _buildCustomHidingSaveCommand(state) {
  const lines = _buildCustomHidingConfig(state).replace(/\n$/, '').split('\n')
  const quotedLines = lines.map((line) => `'${line.replace(/'/g, "'\\''")}'`).join(' ')
  const tmpPath = `${CUSTOM_HIDING_CONFIG_PATH}.tmp`

  return `umask 077; if printf '%s\\n' ${quotedLines} > '${tmpPath}' && mv '${tmpPath}' '${CUSTOM_HIDING_CONFIG_PATH}'; then exit 0; else rm -f '${tmpPath}'; exit 1; fi`
}

function _setCustomHidingStatus(element, message, isError) {
  element.textContent = message
  element.classList.toggle('custom_hiding_error', !!isError)
}

function _applyCustomHidingStateToForm(state, elements) {
  elements.enabled.checked = !!state.enabled
  elements.targetUids.value = state.target_uids.join(', ')
  elements.hidePolicy.value = CUSTOM_HIDING_POLICIES.includes(state.hide_policy) ? state.hide_policy : 'none'
  elements.mountNamespaceCleanup.checked = !!state.mount_namespace_cleanup
  elements.denyUnmount.checked = !!state.deny_unmount
  elements.crashGuard.checked = !!state.crash_guard
  elements.releaseSilentLogs.checked = !!state.release_silent_logs
}

function _readCustomHidingForm(elements) {
  const parsedTargets = _parseCustomHidingTargetUids(elements.targetUids.value)
  if (!parsedTargets.ok) return { ok: false, error: parsedTargets.error }
  if (!CUSTOM_HIDING_POLICIES.includes(elements.hidePolicy.value)) return { ok: false, error: 'invalid_policy' }

  return {
    ok: true,
    state: {
      enabled: elements.enabled.checked,
      target_uids: parsedTargets.uids,
      hide_policy: elements.hidePolicy.value,
      mount_namespace_cleanup: elements.mountNamespaceCleanup.checked,
      deny_unmount: elements.denyUnmount.checked,
      crash_guard: elements.crashGuard.checked,
      release_silent_logs: elements.releaseSilentLogs.checked
    }
  }
}

function _customHidingValidationMessage(error) {
  const strings = customHidingStrings.customHiding
  if (error === 'too_many') return strings.tooManyTargets
  if (error === 'invalid_policy') return strings.invalidPolicy

  return strings.invalidTargets
}

async function _loadCustomHidingConfig(elements) {
  const strings = customHidingStrings.customHiding
  const result = await exec(`/system/bin/cat ${CUSTOM_HIDING_CONFIG_PATH}`)
  _setCustomHidingStatus(elements.saveStatus, '', false)

  if (result.errno !== 0) {
    const stderr = String(result.stderr || '')
    if (!/no such file|not found|does not exist/i.test(stderr)) {
      _setCustomHidingStatus(elements.saveStatus, strings.loadFailed, true)
    }
    _applyCustomHidingStateToForm(_defaultCustomHidingState(), elements)

    return
  }

  const parsed = _parseCustomHidingConfig(result.stdout || '')
  _applyCustomHidingStateToForm(parsed.state, elements)
  if (parsed.warnings.length > 0) {
    _setCustomHidingStatus(elements.saveStatus, strings.loadFailed, true)
  }
}

async function _refreshCustomHidingUapiStatus(elements) {
  const strings = customHidingStrings.customHiding
  const result = await exec(`/system/bin/cat ${CUSTOM_HIDING_UAPI_STATUS_PATH}`)
  const output = result.errno === 0 ? String(result.stdout || '').trim() : ''
  elements.uapiStatus.textContent = output.length > 0 ? output : strings.uapi.unavailable
}

async function _refreshCustomHidingCrashGuardStatus(elements) {
  const strings = customHidingStrings.customHiding
  const result = await exec(`/system/bin/cat ${CUSTOM_HIDING_CRASH_GUARD_STATUS_PATH}`)
  const output = result.errno === 0 ? String(result.stdout || '').trim() : ''
  elements.crashGuardStatus.textContent = output.length > 0 ? output : strings.crashGuard.empty
}

async function _initCustomHiding() {
  customHidingStrings = await getStrings('settings')
  if (!customHidingStrings || !customHidingStrings.customHiding) return

  const elements = {
    enabled: document.getElementById('ch_enabled_switch'),
    targetUids: document.getElementById('ch_target_uids'),
    hidePolicy: document.getElementById('ch_hide_policy'),
    mountNamespaceCleanup: document.getElementById('ch_mount_namespace_cleanup_switch'),
    denyUnmount: document.getElementById('ch_deny_unmount_switch'),
    crashGuard: document.getElementById('ch_crash_guard_switch'),
    releaseSilentLogs: document.getElementById('ch_release_silent_logs_switch'),
    saveButton: document.getElementById('ch_save_button'),
    saveStatus: document.getElementById('ch_save_status'),
    crashGuardStatus: document.getElementById('ch_crash_guard_status'),
    crashGuardResetButton: document.getElementById('ch_crash_guard_reset_button'),
    uapiStatus: document.getElementById('ch_uapi_status'),
    bugreportButton: document.getElementById('ch_bugreport_button'),
    bugreportStatus: document.getElementById('ch_bugreport_status')
  }

  if (!elements.enabled || !elements.saveButton) return

  utils.addListener(elements.saveButton, 'click', async () => {
    const strings = customHidingStrings.customHiding
    const validation = _readCustomHidingForm(elements)

    /* INFO: Validate the complete form before any file write is attempted. */
    if (!validation.ok) {
      _setCustomHidingStatus(elements.saveStatus, _customHidingValidationMessage(validation.error), true)

      return
    }

    _setCustomHidingStatus(elements.saveStatus, strings.saving, false)

    const result = await exec(_buildCustomHidingSaveCommand(validation.state))
    if (result.errno !== 0) {
      const error = String(result.stderr || '').trim()
      _setCustomHidingStatus(elements.saveStatus, error || strings.saveFailed, true)

      return
    }

    _applyCustomHidingStateToForm(validation.state, elements)
    _setCustomHidingStatus(elements.saveStatus, strings.saved, false)
    toast(strings.saved)
  })

  utils.addListener(elements.crashGuardResetButton, 'click', async () => {
    const strings = customHidingStrings.customHiding
    const result = await exec(`rm -f ${CUSTOM_HIDING_CRASH_GUARD_STATE_PATH} ${CUSTOM_HIDING_CRASH_GUARD_STATUS_PATH}`)
    if (result.errno !== 0) {
      toast(strings.crashGuard.resetFailed)

      return
    }

    toast(strings.crashGuard.resetDone)
    await _refreshCustomHidingCrashGuardStatus(elements)
  })

  utils.addListener(elements.bugreportButton, 'click', async () => {
    if (customHidingBugreportRunning) return
    customHidingBugreportRunning = true

    const strings = customHidingStrings.customHiding
    _setCustomHidingStatus(elements.bugreportStatus, strings.bugreport.running, false)

    try {
      const result = await exec(`/system/bin/sh ${CUSTOM_HIDING_BUGREPORT_PATH}`)
      if (result.errno !== 0) {
        const error = String(result.stderr || result.stdout || '').trim()
        _setCustomHidingStatus(elements.bugreportStatus, error || strings.bugreport.failed, true)

        return
      }

      const output = String(result.stdout || '').trim()
      _setCustomHidingStatus(elements.bugreportStatus, output || strings.bugreport.done, false)
      toast(strings.bugreport.done)
    } finally {
      customHidingBugreportRunning = false
    }
  })

  await _loadCustomHidingConfig(elements)
  await Promise.all([
    _refreshCustomHidingUapiStatus(elements),
    _refreshCustomHidingCrashGuardStatus(elements)
  ])
}

export async function loadOnce() {

}

export async function loadOnceView() {

}

export async function onceViewAfterUpdate() {

}

export async function load() {
  let ConfigState = {
    disableFullscreen: false,
    enableSystemFont: false
  }

  let webui_config = localStorage.getItem('/ReZygisk/webui_config')

  if (!webui_config) {
    localStorage.setItem('/ReZygisk/webui_config', JSON.stringify(ConfigState))
  } else {
    ConfigState = JSON.parse(webui_config)
  }

  utils.addListener(document.getElementById('lang_page_toggle'), 'click', () => {
    loadPage('mini_settings_language')
  })

  utils.addListener(document.getElementById('theme_page_toggle'), 'click', () => {
    loadPage('mini_settings_theme')
  })

  const rz_webui_fullscreen_switch = document.getElementById('rz_webui_fullscreen_switch')
  /* INFO: The saved setting decides, in both directions */
  rz_webui_fullscreen_switch.checked = !!ConfigState.disableFullscreen

  utils.addListener(rz_webui_fullscreen_switch, 'click', () => {
    /* INFO: This is swapped, as it meant to disable the fullscreen */
    ConfigState.disableFullscreen = !ConfigState.disableFullscreen
    _writeState(ConfigState)

    fullScreen(!ConfigState.disableFullscreen)
  })

  const rz_webui_font_switch = document.getElementById('rz_webui_font_switch')
  rz_webui_font_switch.checked = !!ConfigState.enableSystemFont

  utils.addListener(rz_webui_font_switch, 'click', () => {
    /* INFO: This is swapped, as it meant to enable the system font */
    ConfigState.enableSystemFont = !ConfigState.enableSystemFont

    if (ConfigState.enableSystemFont) {
      const headTag = document.getElementsByTagName('head')[0]
      const styleTag = document.createElement('style')

      styleTag.id = 'font-tag'
      headTag.appendChild(styleTag)
      styleTag.innerHTML = `
        :root {
          --font-family: system-ui, -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Oxygen, Ubuntu, Cantarell, 'Open Sans', 'Helvetica Neue', sans-serif
        }`
    } else {
      const fontTag = document.getElementById('font-tag')
      if (fontTag) fontTag.remove()
    }

    _writeState(ConfigState)
  })

  await _initCustomHiding()
}
