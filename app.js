(() => {
  'use strict';

  const byId = (id) => document.getElementById(id);
  const clock = byId('clock');
  const date = byId('date');
  const hourInput = byId('hour');
  const minuteInput = byId('minute');
  const periodInput = byId('period');
  const form = byId('alarm-form');
  const setButton = byId('set-button');
  const testButton = byId('test-button');
  const stopButton = byId('stop-button');
  const clearButton = byId('clear-button');
  const alarmLabel = byId('alarm-label');
  const countdown = byId('countdown');
  const status = byId('status');
  const card = byId('card');
  const requiredElements = [clock, date, hourInput, minuteInput, periodInput, form, setButton,
    testButton, stopButton, clearButton, alarmLabel, countdown, status, card];

  if (requiredElements.some((element) => !element)) {
    console.error('Alarm clock could not start: required page elements are missing.');
    return;
  }

  let alarmAt = null;
  let audioContext = null;
  let oscillators = [];
  let gainNodes = [];
  let toneTimer = null;
  let toneStartedAt = 0;
  let isRinging = false;
  let isPreview = false;
  let lastClockText = '';

  function showStatus(message, kind = '') {
    status.textContent = message;
    status.dataset.kind = kind;
  }

  function updateClock() {
    const now = new Date();
    const parts = new Intl.DateTimeFormat(undefined, {
      hour: '2-digit', minute: '2-digit', second: '2-digit', hour12: true
    }).formatToParts(now);
    const part = (type) => parts.find((item) => item.type === type)?.value ?? '';
    const timeText = `${part('hour').padStart(2, '0')}:${part('minute').padStart(2, '0')}:${part('second').padStart(2, '0')} ${part('dayPeriod')}`;
    if (timeText !== lastClockText) {
      const periodIndex = timeText.lastIndexOf(' ');
      clock.replaceChildren(document.createTextNode(`${timeText.slice(0, periodIndex)} `));
      const period = document.createElement('span');
      period.className = 'period';
      period.textContent = timeText.slice(periodIndex + 1);
      clock.append(period);
      lastClockText = timeText;
    }
    date.textContent = now.toLocaleDateString(undefined, {
      weekday: 'long', month: 'long', day: 'numeric', year: 'numeric'
    });

    if (alarmAt && !isRinging) {
      const remaining = Math.max(0, Math.ceil((alarmAt.getTime() - now.getTime()) / 1000));
      countdown.textContent = formatDuration(remaining);
      if (remaining === 0) ringAlarm();
    }
    if (isPreview && performance.now() - toneStartedAt >= 1800) stopSound(true);
  }

  function formatDuration(seconds) {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const remainder = seconds % 60;
    return `${String(hours).padStart(2, '0')}:${String(minutes).padStart(2, '0')}:${String(remainder).padStart(2, '0')}`;
  }

  async function getAudioContext() {
    const AudioContextClass = window.AudioContext || window.webkitAudioContext;
    if (!AudioContextClass) throw new Error('Web Audio is not supported in this browser.');
    if (!audioContext || audioContext.state === 'closed') audioContext = new AudioContextClass();
    if (audioContext.state === 'suspended') await audioContext.resume();
    if (audioContext.state !== 'running') throw new Error('Audio is unavailable. Check your browser audio permissions.');
    return audioContext;
  }

  async function startSound() {
    const context = await getAudioContext();
    const master = context.createGain();
    master.gain.value = 0.22;
    master.connect(context.destination);
    const startedAt = context.currentTime;

    for (const frequency of [880, 660]) {
      const oscillator = context.createOscillator();
      const gain = context.createGain();
      oscillator.type = 'sine';
      oscillator.frequency.value = frequency;
      gain.gain.value = 0;
      oscillator.connect(gain);
      gain.connect(master);
      oscillator.start();
      oscillators.push(oscillator);
      gainNodes.push(gain);
    }

    const tick = () => {
      if (!audioContext || audioContext.state !== 'running') return;
      const phase = (audioContext.currentTime - startedAt) % 0.9;
      for (let index = 0; index < gainNodes.length; index += 1) {
        const active = index === 0 ? phase < 0.22 : phase >= 0.34 && phase < 0.56;
        const param = gainNodes[index].gain;
        param.cancelScheduledValues(audioContext.currentTime);
        param.setTargetAtTime(active ? 0.85 : 0, audioContext.currentTime, 0.012);
      }
    };
    tick();
    toneTimer = window.setInterval(tick, 40);
  }

  function stopSound() {
    if (toneTimer !== null) {
      window.clearInterval(toneTimer);
      toneTimer = null;
    }
    if (audioContext && audioContext.state !== 'closed') {
      for (const oscillator of oscillators) {
        try { oscillator.stop(); } catch (error) {
          if (!(error instanceof DOMException)) console.error('Could not stop alarm oscillator.', error);
        }
        oscillator.disconnect();
      }
      for (const gain of gainNodes) gain.disconnect();
    }
    oscillators = [];
    gainNodes = [];
    isRinging = false;
    isPreview = false;
    card.classList.remove('ringing');
    stopButton.disabled = true;
    testButton.disabled = false;
  }

  function ringAlarm() {
    if (!alarmAt || isRinging) return;
    alarmAt = null;
    isRinging = true;
    card.classList.add('ringing');
    stopButton.disabled = false;
    testButton.disabled = true;
    clearButton.disabled = true;
    setButton.textContent = 'Set alarm';
    countdown.textContent = 'ALARM';
    showStatus('Alarm is ringing. Press Stop alarm to silence it.', 'success');
    startSound().catch((error) => {
      stopSound();
      alarmLabel.textContent = 'Alarm sound unavailable';
      showStatus(error instanceof Error ? error.message : 'Could not play alarm sound.', 'error');
    });
  }

  form.addEventListener('submit', async (event) => {
    event.preventDefault();
    const hour = Number(hourInput.value);
    const minute = Number(minuteInput.value);
    if (!Number.isInteger(hour) || hour < 1 || hour > 12 || !Number.isInteger(minute) || minute < 0 || minute > 59) {
      showStatus('Enter an hour from 1–12 and minutes from 0–59.', 'error');
      return;
    }

    try {
      await getAudioContext();
    } catch (error) {
      showStatus(error instanceof Error ? error.message : 'Audio could not be enabled.', 'error');
      return;
    }

    stopSound();
    const now = new Date();
    const alarm = new Date(now);
    alarm.setHours((hour % 12) + (periodInput.value === 'PM' ? 12 : 0), minute, 0, 0);
    if (alarm <= now) alarm.setDate(alarm.getDate() + 1);
    alarmAt = alarm;
    const time = alarm.toLocaleTimeString(undefined, { hour: '2-digit', minute: '2-digit', hour12: true });
    alarmLabel.textContent = `${time} · ${alarm.toLocaleDateString(undefined, { weekday: 'short', month: 'short', day: 'numeric' })}`;
    countdown.textContent = formatDuration(Math.ceil((alarm - now) / 1000));
    setButton.textContent = 'Update alarm';
    clearButton.disabled = false;
    showStatus('Alarm set. Keep this page open for it to ring.', 'success');
  });

  testButton.addEventListener('click', async () => {
    stopSound();
    try {
      await startSound();
      isPreview = true;
      toneStartedAt = performance.now();
      stopButton.disabled = false;
      testButton.disabled = true;
      showStatus('Playing alarm sound preview…', 'success');
    } catch (error) {
      stopSound();
      showStatus(error instanceof Error ? error.message : 'Could not play test sound.', 'error');
    }
  });

  stopButton.addEventListener('click', () => {
    const wasRinging = isRinging;
    const wasPreview = isPreview;
    stopSound();
    if (wasRinging) {
      alarmLabel.textContent = 'Not set';
      countdown.textContent = '—';
    }
    showStatus(wasPreview ? 'Sound preview stopped.' : 'Alarm sound stopped.', 'success');
  });

  clearButton.addEventListener('click', () => {
    alarmAt = null;
    alarmLabel.textContent = 'Not set';
    countdown.textContent = '—';
    clearButton.disabled = true;
    setButton.textContent = 'Set alarm';
    showStatus('Alarm cleared.');
  });

  window.addEventListener('pagehide', () => {
    if (toneTimer !== null) window.clearInterval(toneTimer);
    if (audioContext && audioContext.state !== 'closed') audioContext.close();
  });

  updateClock();
  window.setInterval(updateClock, 250);
})();
