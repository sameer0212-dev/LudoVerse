// voice.js - real-time voice chat for the players of one room.
//
//  * Audio travels directly between browsers with WebRTC (RTCPeerConnection, Opus audio).
//    The C++ server never receives audio; it only relays small JSON "signaling" messages
//    (VOICE_SIGNAL: SDP offers/answers and ICE candidates) between players of the SAME room.
//  * A full mesh is used: every player has one connection to every other player (2-4 players
//    = at most 3 connections per browser). The player who arrives later sends the offers.
//  * Connections are receive-ready right after joining a room, but the microphone is NEVER
//    opened until the player taps their own microphone button (browser permission prompt).
//  * Muting stops the microphone track completely (the browser's recording indicator goes off).
//  * Nothing is recorded, stored or played back to the speaker: your own voice is never
//    attached to an audio element.
const Voice = (function () {
  'use strict';

  const CFG = window.LUDOVERSE_VOICE_CONFIG || {};
  const RTC_CONFIG = {
    iceServers: (CFG.iceServers && CFG.iceServers.length) ? CFG.iceServers : [{ urls: 'stun:stun.l.google.com:19302' }],
    iceTransportPolicy: CFG.iceTransportPolicy || 'all',
    bundlePolicy: 'max-bundle'
  };
  const MIC_CONSTRAINTS = {
    audio: { echoCancellation: true, noiseSuppression: true, autoGainControl: true, channelCount: 1 },
    video: false
  };
  const MAX_PEERS = 4;                 // a room has at most 4 players (3 others); a little slack
  const CONNECT_TIMEOUT_MS = 20000;    // a connection that is not up after this long is retried
  const DISCONNECT_GRACE_MS = 4000;    // "disconnected" often heals by itself: wait before restarting
  const MAX_RETRIES = 3;
  const SPEAK_LEVEL = 0.03;            // loudness (RMS 0..1) that counts as speaking
  const SPEAK_HOLD_MS = 300;           // keep the "speaking" light on briefly between words

  const ICONS = {
    mic: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/></svg>',
    micOff: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 9v2a3 3 0 0 0 5.1 2.1M15 10V6a3 3 0 0 0-5.9-.8M5 11a7 7 0 0 0 11.2 5.6M19 11a7 7 0 0 1-.6 2.8M12 18v3"/><path d="M3 3l18 18"/></svg>',
    speakerOff: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M11 5 6 9H3v6h3l5 4V5z"/><path d="M16 9l5 6M21 9l-5 6"/></svg>'
  };

  // ------------------------------------------------------------ state
  let myId = '';
  let roomCode = '';
  let joined = false;                  // VOICE_JOIN was sent for the current room
  let roomHasAI = false;               // voice chat is hidden in matches against the computer
  let names = {};                      // playerId -> name (from GAME_STATE, for messages)
  const peers = {};                    // playerId -> peer entry (see makePeer)
  const mic = { on: false, busy: false, stream: null, track: null, meter: null, speaking: false, lastLoud: 0, error: '', attempt: 0 };
  let audioBlocked = false;            // the browser refused to start playing remote audio
  let audioCtx = null;
  let meterTimer = null;
  let audioHost = null;

  const supported = !!(window.RTCPeerConnection);

  // ------------------------------------------------------------ small helpers
  function randomId() {
    try { const a = new Uint32Array(2); crypto.getRandomValues(a); return a[0].toString(36) + a[1].toString(36); }
    catch (e) { return String(Math.random()).slice(2) + Date.now().toString(36); }
  }
  function nameOf(id) { return names[id] || 'a player'; }
  // Where players should open the game to get a secure page (the HTTPS front door, see tools/https-proxy.js).
  function secureUrl() { return 'https://' + (location.hostname || 'this-pc') + ':' + (CFG.httpsPort || 8443); }
  function insecurePage() { return window.isSecureContext === false; }
  function sendSignal(to, signal) { Net.send({ type: 'VOICE_SIGNAL', to: to, signal: signal }); }
  function logWarn(what, err) { try { console.warn('[voice] ' + what, err && (err.message || err)); } catch (e) {} }

  function getAudioCtx() {
    if (!audioCtx) {
      const Ctor = window.AudioContext || window.webkitAudioContext;
      if (!Ctor) return null;
      try { audioCtx = new Ctor(); } catch (e) { return null; }
    }
    if (audioCtx.state === 'suspended') audioCtx.resume().catch(function () {});
    return audioCtx;
  }

  // A "meter" measures how loud a MediaStream is (used only for the speaking light).
  // It is NOT connected to the speakers, so it can never play anything back.
  function makeMeter(stream) {
    const ctx = getAudioCtx();
    if (!ctx) return null;
    try {
      const src = ctx.createMediaStreamSource(stream);
      const an = ctx.createAnalyser();
      an.fftSize = 512;
      src.connect(an);
      const data = new Uint8Array(an.fftSize);
      return {
        level: function () {
          an.getByteTimeDomainData(data);
          let sum = 0;
          for (let i = 0; i < data.length; i++) { const v = (data[i] - 128) / 128; sum += v * v; }
          return Math.sqrt(sum / data.length);
        },
        close: function () { try { src.disconnect(); } catch (e) {} }
      };
    } catch (e) { logWarn('meter', e); return null; }
  }

  // ------------------------------------------------------------ peers (one per other player)
  function makePeer(id) {
    return {
      id: id, pc: null, sid: '', initiator: false, tr: null,
      micOn: false, state: 'idle',        // idle | connecting | connected | reconnecting | failed
      audio: null, stream: null, meter: null, speaking: false, lastLoud: 0, localMuted: false,
      pending: [], remoteSet: false, outQueue: [], sentDesc: false,
      retries: 0, connectTimer: null, discTimer: null
    };
  }

  function peerCount() { return Object.keys(peers).length; }

  function getPeer(id) {
    if (!peers[id]) {
      if (peerCount() >= MAX_PEERS) return null;
      peers[id] = makePeer(id);
    }
    return peers[id];
  }

  function clearTimers(p) {
    clearTimeout(p.connectTimer); p.connectTimer = null;
    clearTimeout(p.discTimer); p.discTimer = null;
  }

  function closePc(p) {
    clearTimers(p);
    if (p.pc) {
      const pc = p.pc;
      p.pc = null;                         // callbacks check p.pc === pc, so old events are ignored
      pc.onicecandidate = pc.ontrack = pc.oniceconnectionstatechange = pc.onconnectionstatechange = null;
      try { pc.close(); } catch (e) {}
    }
    p.tr = null; p.remoteSet = false; p.pending = []; p.outQueue = []; p.sentDesc = false;
    stopRemote(p);
  }

  function stopRemote(p) {
    if (p.meter) { p.meter.close(); p.meter = null; }
    if (p.audio) { try { p.audio.pause(); } catch (e) {} p.audio.srcObject = null; if (p.audio.parentNode) p.audio.parentNode.removeChild(p.audio); p.audio = null; }
    p.stream = null;
    if (p.speaking) { p.speaking = false; refreshBadges(); }
  }

  function removePeer(id) {
    const p = peers[id];
    if (!p) return;
    closePc(p);
    delete peers[id];
    refreshAll();
  }

  function createPc(p, sid) {
    const pc = new RTCPeerConnection(RTC_CONFIG);
    p.pc = pc; p.sid = sid; p.remoteSet = false; p.pending = []; p.outQueue = []; p.sentDesc = false;
    p.state = 'connecting';

    pc.onicecandidate = function (ev) {
      if (p.pc !== pc || !ev.candidate) return;
      const sig = { kind: 'candidate', sid: sid, candidate: ev.candidate.toJSON ? ev.candidate.toJSON() : ev.candidate };
      if (p.sentDesc) sendSignal(p.id, sig); else p.outQueue.push(sig);   // never send a candidate before the offer/answer
    };
    pc.ontrack = function (ev) { if (p.pc === pc) attachRemote(p, ev.track); };
    pc.oniceconnectionstatechange = function () { if (p.pc === pc) onIceState(p, pc); };
    pc.onconnectionstatechange = function () {
      if (p.pc === pc && pc.connectionState === 'failed') recover(p, 'failed');
    };

    clearTimeout(p.connectTimer);
    p.connectTimer = setTimeout(function () { if (p.pc === pc && p.state !== 'connected') recover(p, 'timeout'); }, CONNECT_TIMEOUT_MS);
    refreshAll();
    return pc;
  }

  function flushOut(p) {
    p.sentDesc = true;
    const q = p.outQueue; p.outQueue = [];
    q.forEach(function (s) { sendSignal(p.id, s); });
  }

  // Add ICE candidates that arrived before the remote description was set.
  function flushPending(p) {
    const q = p.pending; p.pending = [];
    q.forEach(function (c) { if (p.pc) p.pc.addIceCandidate(c).catch(function (e) { logWarn('addIceCandidate', e); }); });
  }

  // ---- offerer side
  function startSession(p) {
    closePc(p);
    p.initiator = true;
    const pc = createPc(p, randomId());
    // One audio transceiver in both directions. The microphone track is attached/removed later
    // with replaceTrack(), so turning the mic on or off never needs a new negotiation.
    p.tr = pc.addTransceiver(mic.track || 'audio', { direction: 'sendrecv' });
    negotiate(p, false);
  }

  async function negotiate(p, iceRestart) {
    const pc = p.pc;
    if (!pc) return;
    try {
      p.sentDesc = false;
      const offer = await pc.createOffer(iceRestart ? { iceRestart: true } : undefined);
      if (p.pc !== pc) return;
      await pc.setLocalDescription(offer);
      if (p.pc !== pc) return;
      sendSignal(p.id, { kind: 'offer', sid: p.sid, sdp: pc.localDescription.sdp });
      flushOut(p);
    } catch (e) { logWarn('createOffer', e); if (p.pc === pc) recover(p, 'offer-error'); }
  }

  // ---- answerer side
  async function handleOffer(p, sig) {
    if (typeof sig.sdp !== 'string' || typeof sig.sid !== 'string') return;
    if (p.pc && sig.sid !== p.sid) {
      // A brand-new session from the other side. If we both started one at the same moment,
      // the player with the smaller id wins and keeps being the offerer.
      if (p.pc.signalingState === 'have-local-offer' && myId < p.id) return;
      closePc(p);
    }
    if (!p.pc) { p.initiator = false; createPc(p, sig.sid); }
    const pc = p.pc;
    try {
      await pc.setRemoteDescription({ type: 'offer', sdp: sig.sdp });
      if (p.pc !== pc) return;
      p.remoteSet = true; flushPending(p);
      const trs = pc.getTransceivers();
      p.tr = null;
      for (let i = 0; i < trs.length; i++) if (trs[i].receiver && trs[i].receiver.track && trs[i].receiver.track.kind === 'audio') { p.tr = trs[i]; break; }
      if (p.tr) {
        p.tr.direction = 'sendrecv';       // we want to be able to talk back without renegotiating
        if (mic.track) await p.tr.sender.replaceTrack(mic.track);
      }
      const answer = await pc.createAnswer();
      if (p.pc !== pc) return;
      await pc.setLocalDescription(answer);
      if (p.pc !== pc) return;
      sendSignal(p.id, { kind: 'answer', sid: p.sid, sdp: pc.localDescription.sdp });
      flushOut(p);
    } catch (e) { logWarn('handleOffer', e); if (p.pc === pc) recover(p, 'answer-error'); }
  }

  async function handleAnswer(p, sig) {
    if (!p.pc || sig.sid !== p.sid || typeof sig.sdp !== 'string') return;
    const pc = p.pc;
    if (pc.signalingState !== 'have-local-offer') return;
    try {
      await pc.setRemoteDescription({ type: 'answer', sdp: sig.sdp });
      if (p.pc !== pc) return;
      p.remoteSet = true; flushPending(p);
    } catch (e) { logWarn('handleAnswer', e); if (p.pc === pc) recover(p, 'answer-error'); }
  }

  function handleCandidate(p, sig) {
    if (!p.pc || sig.sid !== p.sid || !sig.candidate) return;
    if (p.remoteSet) p.pc.addIceCandidate(sig.candidate).catch(function (e) { logWarn('addIceCandidate', e); });
    else p.pending.push(sig.candidate);
  }

  // ---- connection health
  function onIceState(p, pc) {
    const s = pc.iceConnectionState;
    if (s === 'connected' || s === 'completed') {
      clearTimers(p);
      p.state = 'connected'; p.retries = 0;
      refreshAll();
    } else if (s === 'disconnected') {
      if (p.state === 'connected') p.state = 'reconnecting';
      clearTimeout(p.discTimer);
      p.discTimer = setTimeout(function () { if (p.pc === pc && pc.iceConnectionState === 'disconnected') recover(p, 'disconnected'); }, DISCONNECT_GRACE_MS);
      refreshAll();
    } else if (s === 'failed') {
      recover(p, 'failed');
    }
  }

  // Try to repair a connection: the offerer restarts ICE, the other side asks it to.
  function recover(p, why) {
    if (!p.pc) return;
    clearTimers(p);
    if (p.retries >= MAX_RETRIES) {
      p.state = 'failed';
      refreshAll();
      return;
    }
    p.retries++;
    p.state = 'reconnecting';
    const pc = p.pc;
    p.connectTimer = setTimeout(function () { if (p.pc === pc && p.state !== 'connected') recover(p, 'timeout'); }, CONNECT_TIMEOUT_MS);
    if (p.initiator) negotiate(p, true);
    else sendSignal(p.id, { kind: 'restart', sid: p.sid });
    refreshAll();
  }

  // Manual retry (status bar button): build a completely fresh connection.
  function retryAll() {
    Object.keys(peers).forEach(function (id) {
      const p = peers[id];
      if (p.state === 'failed' || !p.pc) { p.retries = 0; startSession(p); }
    });
  }

  // ------------------------------------------------------------ remote audio
  function attachRemote(p, track) {
    if (track.kind !== 'audio') return;
    p.stream = new MediaStream([track]);
    if (!p.audio) {
      const a = document.createElement('audio');
      a.autoplay = true;
      a.setAttribute('playsinline', '');
      a.dataset.voicePeer = p.id;
      host().appendChild(a);
      p.audio = a;
    }
    p.audio.muted = p.localMuted;
    p.audio.srcObject = p.stream;
    playAudio(p);
    if (p.meter) p.meter.close();
    p.meter = makeMeter(p.stream);
    ensureMeterTimer();
  }

  function host() {
    if (!audioHost) {
      audioHost = document.createElement('div');
      audioHost.id = 'voiceAudio';
      audioHost.hidden = true;
      document.body.appendChild(audioHost);
    }
    return audioHost;
  }

  function playAudio(p) {
    if (!p.audio) return;
    const r = p.audio.play();
    if (r && r.catch) r.catch(function (e) {
      if (e && e.name === 'NotAllowedError') { audioBlocked = true; refreshAll(); }   // needs a tap: see unlockAudio()
      else logWarn('audio play', e);
    });
  }

  // Browsers only start playing sound after a tap/click. Called from a user gesture.
  function unlockAudio() {
    getAudioCtx();
    audioBlocked = false;
    Object.keys(peers).forEach(function (id) { playAudio(peers[id]); });
    refreshAll();
  }

  // ------------------------------------------------------------ speaking indicator
  function ensureMeterTimer() {
    if (meterTimer) return;
    meterTimer = setInterval(function () {
      const now = Date.now();
      let changed = false;
      if (mic.on && mic.meter) {
        if (mic.meter.level() > SPEAK_LEVEL) mic.lastLoud = now;
        const s = now - mic.lastLoud < SPEAK_HOLD_MS;
        if (s !== mic.speaking) { mic.speaking = s; changed = true; }
      }
      Object.keys(peers).forEach(function (id) {
        const p = peers[id];
        let s = false;
        if (p.meter && p.micOn && !p.localMuted) {
          if (p.meter.level() > SPEAK_LEVEL) p.lastLoud = now;
          s = now - p.lastLoud < SPEAK_HOLD_MS;
        }
        if (s !== p.speaking) { p.speaking = s; changed = true; }
      });
      if (changed) refreshBadges();
    }, 120);
  }

  // ------------------------------------------------------------ microphone
  function micErrorText(err) {
    const n = err && err.name;
    if (n === 'NotAllowedError' || n === 'PermissionDeniedError' || n === 'SecurityError')
      return 'Microphone blocked. Allow it in your browser\u2019s site settings, then tap the mic to try again. The game keeps working.';
    if (n === 'NotFoundError' || n === 'DevicesNotFoundError' || n === 'OverconstrainedError')
      return 'No microphone found. Plug one in and tap the mic to try again.';
    if (n === 'NotReadableError' || n === 'TrackStartError' || n === 'AbortError')
      return 'Your microphone is being used by another app. Close it and tap the mic to try again.';
    return 'Could not start the microphone. Tap the mic to try again.';
  }

  async function enableMic() {
    if (mic.on || mic.busy) return;
    if (!joined) { UI.toast('Voice chat is not ready yet.', true); return; }
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      mic.error = window.isSecureContext === false
        ? 'The microphone needs a secure page. Open this game at ' + secureUrl() + ' instead (see README, "Voice chat over HTTPS").'
        : 'This browser cannot use a microphone.';
      UI.toast(mic.error, true); refreshAll(); return;
    }
    mic.busy = true; mic.error = '';
    const attempt = ++mic.attempt;
    refreshAll();
    getAudioCtx();                                     // this tap also unlocks audio playback
    unlockAudio();
    let stream = null;
    try {
      stream = await navigator.mediaDevices.getUserMedia(MIC_CONSTRAINTS);   // browser permission prompt
    } catch (e) {
      mic.busy = false;
      if (attempt === mic.attempt) { mic.error = micErrorText(e); UI.toast(mic.error, true); }
      refreshAll();
      return;
    }
    // The player may have left the room (or tapped again) while the permission prompt was open.
    if (attempt !== mic.attempt || !joined) {
      stream.getTracks().forEach(function (t) { t.stop(); });
      mic.busy = false; refreshAll();
      return;
    }
    mic.stream = stream;
    mic.track = stream.getAudioTracks()[0];
    mic.track.addEventListener('ended', function () {     // unplugged, or permission revoked while talking
      if (mic.on && mic.track && mic.track.readyState === 'ended') disableMic('Your microphone was disconnected or its permission was removed.', true);
    });
    mic.on = true; mic.busy = false; mic.lastLoud = 0;
    mic.meter = makeMeter(stream);
    ensureMeterTimer();
    Object.keys(peers).forEach(function (id) {
      const p = peers[id];
      if (p.tr && p.pc) p.tr.sender.replaceTrack(mic.track).catch(function (e) { logWarn('replaceTrack', e); });
    });
    Net.send({ type: 'VOICE_MIC', micOn: true });
    refreshAll();
  }

  // Stops the microphone completely: tracks are stopped (hardware released) and nothing is sent.
  function disableMic(message, isError) {
    mic.attempt++;                                      // cancels a permission prompt that is still open
    const wasOn = mic.on;
    mic.on = false; mic.busy = false; mic.speaking = false;
    Object.keys(peers).forEach(function (id) {
      const p = peers[id];
      if (p.tr && p.pc) p.tr.sender.replaceTrack(null).catch(function () {});
    });
    if (mic.meter) { mic.meter.close(); mic.meter = null; }
    if (mic.stream) mic.stream.getTracks().forEach(function (t) { t.stop(); });
    mic.stream = null; mic.track = null;
    if (message) { mic.error = isError ? message : ''; if (isError) UI.toast(message, true); }
    if (wasOn) Net.send({ type: 'VOICE_MIC', micOn: false });
    refreshAll();
  }

  function toggleMic() {
    if (mic.on) { mic.error = ''; disableMic(); }
    else enableMic();
  }

  function toggleLocalMute(id) {
    const p = peers[id];
    if (!p) return;
    p.localMuted = !p.localMuted;
    if (p.audio) p.audio.muted = p.localMuted;
    UI.toast(p.localMuted ? 'You muted ' + nameOf(id) + ' (only for you).' : 'You can hear ' + nameOf(id) + ' again.');
    refreshAll();
  }

  // Watch the browser's microphone permission: if it is revoked while talking, switch the mic off.
  function watchPermission() {
    try {
      if (!navigator.permissions || !navigator.permissions.query) return;
      navigator.permissions.query({ name: 'microphone' }).then(function (st) {
        st.onchange = function () {
          if (st.state === 'denied' && mic.on) disableMic('Microphone permission was removed, so your mic was turned off.', true);
        };
      }).catch(function () {});
    } catch (e) {}
  }

  // ------------------------------------------------------------ room lifecycle (called from app.js)
  function resetAll() {
    disableMic();
    Object.keys(peers).forEach(function (id) { closePc(peers[id]); delete peers[id]; });
    joined = false; roomCode = ''; roomHasAI = false; names = {}; mic.error = ''; audioBlocked = false;
    if (meterTimer) { clearInterval(meterTimer); meterTimer = null; }
    refreshAll();
  }

  function onRoomJoined(playerId, code) {
    resetAll();                                        // a previous room's voice chat is closed first
    myId = playerId; roomCode = code;
    if (!supported) { refreshAll(); return; }
    joined = true;
    Net.send({ type: 'VOICE_JOIN' });
    refreshAll();
  }

  function onRoomLeft() { resetAll(); }
  function onConnection(status) { if (status === 'closed') resetAll(); }

  function onState(state) {
    roomHasAI = state.players.some(function (p) { return p.isAI; });
    names = {};
    state.players.forEach(function (p) { names[p.id] = p.name; });
    refreshAll();
  }

  // ------------------------------------------------------------ server messages
  function onVoiceReady() {
    // VOICE_PEERS: the players already in voice chat. We are the newcomer, so we send the offers.
    Net.on('VOICE_PEERS', function (m) {
      if (!joined || m.roomCode !== roomCode || !Array.isArray(m.peers)) return;
      m.peers.forEach(function (e) {
        if (!e || typeof e.playerId !== 'string' || e.playerId === myId) return;
        const p = getPeer(e.playerId);
        if (!p) return;
        p.micOn = !!e.micOn;
        if (!p.pc) startSession(p);
      });
      refreshAll();
    });
    // A newcomer will send us an offer; just remember them so their icon appears.
    Net.on('VOICE_PEER_JOINED', function (m) {
      if (!joined || typeof m.playerId !== 'string' || m.playerId === myId) return;
      const p = getPeer(m.playerId);
      if (p) p.micOn = !!m.micOn;
      refreshAll();
    });
    Net.on('VOICE_PEER_LEFT', function (m) { if (typeof m.playerId === 'string') removePeer(m.playerId); });
    Net.on('VOICE_PEER_MIC', function (m) {
      const p = peers[m.playerId];
      if (!p) return;
      p.micOn = !!m.micOn;
      if (!p.micOn && p.speaking) p.speaking = false;
      refreshAll();
    });
    Net.on('VOICE_SIGNAL', function (m) {
      if (!joined || typeof m.from !== 'string' || !m.signal || typeof m.signal !== 'object') return;
      const sig = m.signal;
      const p = getPeer(m.from);
      if (!p) return;
      if (sig.kind === 'offer') handleOffer(p, sig);
      else if (sig.kind === 'answer') handleAnswer(p, sig);
      else if (sig.kind === 'candidate') handleCandidate(p, sig);
      else if (sig.kind === 'restart') { if (p.initiator && p.pc && sig.sid === p.sid) negotiate(p, true); }
    });
  }

  // ------------------------------------------------------------ user interface
  // Creates the microphone icon for one player row. Returns null when no icon should be shown
  // (computer players, matches against the AI). Rows are rebuilt on every GAME_STATE, so
  // refreshBadges() fills in the current state afterwards.
  function badge(player) {
    if (!player || player.isAI || roomHasAI || !roomCode) return null;
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'mic-btn';
    b.dataset.voiceId = player.id;
    b.onclick = function () { player.id === myId ? toggleMic() : toggleLocalMute(player.id); };
    paintBadge(b);
    return b;
  }

  function paintBadge(b) {
    const id = b.dataset.voiceId;
    const isMe = id === myId;
    let icon = 'micOff', label = '', cls = 'mic-btn';
    if (isMe) {
      cls += ' self';
      if (!supported) { cls += ' off disabled'; label = 'Voice chat is not supported in this browser'; b.disabled = true; }
      else if (mic.busy) { cls += ' pending'; icon = 'mic'; label = 'Waiting for microphone permission\u2026'; }
      else if (mic.on) { cls += ' on' + (mic.speaking ? ' speaking' : ''); icon = 'mic'; label = 'Microphone on - tap to mute'; }
      else { cls += ' off' + (mic.error ? ' problem' : ''); label = 'Microphone off - tap to talk'; }
    } else {
      const p = peers[id];
      const who = nameOf(id);
      if (!p) { cls += ' off unavailable'; label = who + ': voice chat not connected'; }
      else if (p.localMuted) { cls += ' off locmuted'; icon = 'speakerOff'; label = 'You muted ' + who + ' - tap to hear them again'; }
      else if (p.micOn) {
        cls += ' on' + (p.speaking ? ' speaking' : '') + (p.state !== 'connected' ? ' pending' : '');
        icon = 'mic';
        label = who + ': microphone on' + (p.state === 'connected' ? ' - tap to mute for you' : ' (connecting audio\u2026)');
      }
      else { cls += ' off'; label = who + ': microphone off - tap to mute for you'; }
    }
    b.className = cls;
    b.title = label;
    b.setAttribute('aria-label', label);
    if (b.dataset.icon !== icon) { b.innerHTML = ICONS[icon]; b.dataset.icon = icon; }   // constant markup, no user data
  }

  function refreshBadges() {
    document.querySelectorAll('.mic-btn[data-voice-id]').forEach(paintBadge);
  }

  function status() {
    if (!roomCode || roomHasAI || !supported) return null;
    const list = Object.keys(peers).map(function (id) { return peers[id]; });
    const failed = list.filter(function (p) { return p.state === 'failed'; });
    if (mic.busy) return { level: 'connecting', text: 'Waiting for microphone permission\u2026' };
    if (mic.error) return { level: 'error', text: mic.error };
    if (audioBlocked && list.length) return { level: 'error', text: 'Your browser is blocking sound.', action: 'sound', actionText: 'Enable sound' };
    if (failed.length) return { level: 'error', text: 'Audio could not connect with ' + nameOf(failed[0].id) + (failed.length > 1 ? ' and others' : '') + '.', action: 'retry', actionText: 'Retry' };
    if (list.some(function (p) { return p.state === 'reconnecting'; })) return { level: 'connecting', text: 'Reconnecting audio\u2026' };
    if (list.some(function (p) { return p.state === 'connecting' || p.state === 'idle'; })) return { level: 'connecting', text: 'Connecting audio\u2026' };
    if (insecurePage() && !mic.on) return { level: 'idle', text: 'You can listen. To talk, open ' + secureUrl() + ' (the microphone needs HTTPS).' };
    if (!list.length) return { level: 'idle', text: mic.on ? 'Mic on. Waiting for other players.' : 'Voice chat ready. Tap the mic to talk.' };
    return { level: 'ok', text: mic.on ? 'Mic on. Voice connected.' : 'Voice connected. Tap the mic to talk.' };
  }

  function refreshBar() {
    const s = status();
    document.querySelectorAll('.voice-bar').forEach(function (bar) {
      bar.classList.toggle('hidden', !s);
      if (!s) return;
      bar.dataset.level = s.level;
      bar.querySelector('.voice-text').textContent = s.text;
      const btn = bar.querySelector('.voice-action');
      btn.classList.toggle('hidden', !s.action);
      btn.dataset.action = s.action || '';
      btn.textContent = s.actionText || '';
    });
  }

  function refreshAll() { refreshBadges(); refreshBar(); }

  function initUi() {
    document.querySelectorAll('.voice-bar .voice-action').forEach(function (btn) {
      btn.onclick = function () {
        if (btn.dataset.action === 'sound') unlockAudio();
        else if (btn.dataset.action === 'retry') retryAll();
      };
    });
    // Any tap while sound is blocked unlocks it (autoplay policy: sound needs a user gesture).
    document.addEventListener('pointerdown', function () { if (audioBlocked) unlockAudio(); }, true);
    window.addEventListener('pagehide', function () { disableMic(); Object.keys(peers).forEach(function (id) { closePc(peers[id]); }); });
    watchPermission();
    onVoiceReady();
  }

  initUi();

  return {
    onRoomJoined: onRoomJoined, onRoomLeft: onRoomLeft, onConnection: onConnection, onState: onState,
    badge: badge, supported: supported,
    // exposed for tests / debugging only
    _debug: function () {
      return { joined: joined, roomCode: roomCode, micOn: mic.on, micError: mic.error, audioBlocked: audioBlocked,
               peers: Object.keys(peers).map(function (id) { const p = peers[id]; return { id: id, state: p.state, micOn: p.micOn, ice: p.pc ? p.pc.iceConnectionState : '', speaking: p.speaking, hasStream: !!p.stream, muted: p.localMuted }; }) };
    }
  };
})();
