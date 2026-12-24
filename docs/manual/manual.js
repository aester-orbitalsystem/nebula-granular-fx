'use strict'
const one = (s, from = document) => from.querySelector(s), all = (s, from = document) => [...from.querySelectorAll(s)]
const still = matchMedia('(prefers-reduced-motion: reduce)')
const make = (tag, set = {}) => Object.assign(document.createElement(tag), set)

// A ring as the plugin draws it: from white to violet as the value grows, 270 degrees, a stroke of 8.7 % of its width.
const place = (turn, r) => { const a = (135 + 270 * turn) * Math.PI / 180; return `${(50 + r * Math.cos(a)).toFixed(2)} ${(50 + r * Math.sin(a)).toFixed(2)}` }
const arc = (from, to, r = 44) => `M${place(from, r)}A${r} ${r} 0 ${to - from > 2 / 3 ? 1 : 0} 1 ${place(to, r)}`
function ring(value, middle, gold, text = '') {
  const [from, to] = middle ? [Math.min(.5, value), Math.max(.5, value)] : [0, value]
  const mix = Math.round(100 * (middle ? Math.abs(value - .5) * 2 : value))
  const colour = gold ? 'var(--gold)' : `color-mix(in srgb,var(--accent) ${mix}%,#f4eeff)`
  return `<svg viewBox="0 0 100 100" class="mark" aria-hidden="true"><g fill="none" stroke-width="8.7" stroke-linecap="round"><path class="base" d="${arc(0, .9999)}"/>`
    + (to - from > .004 ? `<path d="${arc(from, to)}" style="stroke:${colour}"/>` : '') + `</g><text x="50" y="57">${text}</text></svg>`
}
const icons = {
  switch: '<svg viewBox="0 0 100 100" class="mark" aria-hidden="true"><rect x="8" y="26" width="84" height="48" rx="24" fill="#2a2536"/><circle cx="33" cy="50" r="16" fill="#b3abc7"/></svg>',
  menu: '<svg viewBox="0 0 100 100" class="mark" aria-hidden="true"><rect x="5" y="24" width="90" height="52" rx="9" fill="#140f20" stroke="#7a6e98" stroke-width="4"/><path d="M58 45l11 11 11-11" fill="none" stroke="#ece7f6" stroke-width="6"/></svg>',
  panic: '<svg viewBox="0 0 100 100" class="mark" aria-hidden="true"><rect x="8" y="8" width="84" height="84" rx="16" fill="none" stroke="#7a6e98" stroke-width="4"/><path d="M50 28v28" stroke="#ece7f6" stroke-width="7" stroke-linecap="round"/><circle cx="50" cy="71" r="4.5" fill="#ece7f6"/></svg>',
}

// Beside each control, how it looks in a new Nebula. The list of settings knows its value.
for (const row of all('tr[data-kind]')) {
  const { kind, place: v, middle, p } = row.dataset
  const icon = kind === 'ring' ? ring(+v, middle, p === 'texture') : icons[kind]
  row.cells[0].insertAdjacentHTML('afterbegin', icon)
  for (const c of all(`[data-c="${p}"]`)) c.insertAdjacentHTML('afterbegin', icon)
}
one('[data-c=panic]').insertAdjacentHTML('afterbegin', icons.panic)

// The star of the logo goes once around its ellipse from the top of the page to its end.
const star = one('#star'), ellipse = one('#ellipse'), links = all('#list a'), parts = links.map(a => one(a.hash))
const whole = ellipse.getTotalLength()
let waiting = false
function follow() {
  waiting = false
  const read = Math.min(1, scrollY / Math.max(1, document.documentElement.scrollHeight - innerHeight))
  if (still.matches || read < .002) star.setAttribute('transform', 'translate(46 28)')
  else {
    // From the middle of the logo to the ellipse, then along it.
    const p = ellipse.getPointAtLength(whole * Math.max(0, read - .01) / .99), away = Math.min(1, read / .02)
    star.setAttribute('transform', `translate(${46 + (p.x - 46) * away} ${28 + (p.y - 28) * away}) scale(${1 - .35 * away})`)
  }
  let now = -1
  parts.forEach((part, i) => { if (part.getBoundingClientRect().top < innerHeight * .35) now = i })
  links.forEach((a, i) => i === now ? a.setAttribute('aria-current', 'true') : a.removeAttribute('aria-current'))
  one('#here').textContent = now < 0 ? 'The manual' : links[now].textContent
}
const soon = () => { if (!waiting) { waiting = true; requestAnimationFrame(follow) } }
addEventListener('scroll', soon, { passive: true }); addEventListener('resize', soon); follow()
const list = one('#list'), opener = one('#open-list')
const showList = on => { list.classList.toggle('open', on); opener.setAttribute('aria-expanded', on) }
opener.onclick = () => showList(!list.classList.contains('open'))
list.onclick = e => { if (e.target.closest('a')) showList(false) }
addEventListener('keydown', e => { if (e.key === 'Escape' && list.classList.contains('open')) { showList(false); opener.focus() } })

// Sounds: one at a time, and a second click stops.
const player = new Audio(); player.preload = 'none'
let playing = null
const names = new Map
function stop() { player.pause(); if (playing) { playing.setAttribute('aria-pressed', 'false'); playing.style.setProperty('--p', 0) } playing = null }
for (const b of all('.play')) {
  names.set(b, b.textContent)
  b.setAttribute('aria-pressed', 'false')
  b.insertAdjacentHTML('afterbegin', '<svg viewBox="0 0 36 36" aria-hidden="true"><circle cx="18" cy="18" r="15.915"/><circle class="done" cx="18" cy="18" r="15.915"/><path class="start" d="M14.5 11.5v13l10-6.5z"/><path class="stop" d="M13 13h10v10H13z"/></svg>')
  b.onclick = () => {
    const again = playing === b
    stop(); sketch.stop()
    if (again) return
    playing = b; b.setAttribute('aria-pressed', 'true')
    player.src = `sound/${b.dataset.sound}.mp3`
    player.play().catch(() => { if (playing === b) stop() })
  }
}
player.ontimeupdate = () => playing?.style.setProperty('--p', 100 * player.currentTime / (player.duration || 1e9))
player.onended = stop

// The sketch of grains. Each grain is a piece of the trumpet with a fade at both ends.
const sketch = (() => {
  const box = one('#sketch'), canvas = one('canvas', box), g = canvas.getContext('2d'), button = one('#sketch-play')
  const knobs = {}, grains = []
  let context, sound, wave, from = 0, next = 0, running = false, out
  for (const el of all('.ring', box)) {
    const d = el.dataset, low = +d.min, high = +d.max, curve = +d.curve
    const start = ((d.start - low) / (high - low)) ** (1 / curve)
    const knob = knobs[d.name.toLowerCase()] = { turn: start, get value() { return low + (high - low) * this.turn ** curve } }
    const text = () => { const v = knob.value; return d.unit === 'x' ? '× ' + v.toFixed(v < 10 ? 1 : 0) : v >= 1000 ? (v / 1000).toFixed(2) + ' s' : Math.round(v) + ' ' + d.unit }
    const show = () => {
      el.innerHTML = ring(knob.turn, false, el.classList.contains('gold'), text()) + d.name
      el.setAttribute('aria-valuenow', Math.round(100 * knob.turn)); el.setAttribute('aria-valuetext', text())
      if (!running) draw()
    }
    const set = t => { knob.turn = Math.min(1, Math.max(0, t)); show() }
    for (const [k, v] of Object.entries({ role: 'slider', tabindex: 0, 'aria-label': d.name, 'aria-valuemin': 0, 'aria-valuemax': 100 })) el.setAttribute(k, v)
    let y = null
    el.onpointerdown = e => { y = e.clientY; el.setPointerCapture(e.pointerId); el.focus({ focusVisible: false }) }
    el.onpointermove = e => { if (y !== null) { set(knob.turn + (y - e.clientY) / (e.shiftKey ? 1000 : 220)); y = e.clientY } }
    el.onpointerup = el.onpointercancel = () => { y = null }
    el.ondblclick = () => set(start)
    el.onkeydown = e => {
      const step = { ArrowUp: .03, ArrowRight: .03, ArrowDown: -.03, ArrowLeft: -.03, PageUp: .15, PageDown: -.15, Home: -1, End: 1 }[e.key]
      if (step) { e.preventDefault(); set(knob.turn + step) }
    }
    knob.show = show
  }
  const W = canvas.width, H = canvas.height, base = H * .62
  function draw() {
    g.clearRect(0, 0, W, H)
    const now = context && running ? context.currentTime : 0, length = sound ? sound.duration : 5.33
    const head = running ? ((now - from) % length) / length : .5
    const bars = 200
    for (let i = 0; i < bars; i++) {
      const h = wave ? wave[i] : .25 + .2 * Math.sin(i * .31) * Math.sin(i * .047)
      g.fillStyle = '#4a4260'; g.fillRect(i / bars * W, base - h * 95, W / bars - 2, h * 190)
    }
    if (!running) {   // what the knobs would do, standing still
      grains.length = 0
      const size = knobs.size.value / 1000, count = Math.max(1, Math.min(24, Math.round(knobs.density.value))), wild = knobs.texture.turn
      for (let i = 0; i < count; i++) {
        const luck = Math.abs(Math.sin(i * 12.9898 + 4.1) * 43758.5453) % 1
        grains.push({ at: head * length - knobs.position.value / 1000 - i * size / count - wild * luck, size, level: 1 - .5 * wild * luck, x: luck - .5, still: true })
      }
    }
    g.globalCompositeOperation = 'lighter'
    for (let i = grains.length; i--;) {
      const grain = grains[i], age = grain.still ? .5 : (now - grain.time) / grain.size
      if (age > 1) { grains.splice(i, 1); continue }
      if (age < 0) continue
      const x = (((grain.at % length) + length) % length) / length * W, w = Math.max(10, grain.size / length * W)
      const light = Math.sin(Math.PI * age) * grain.level, y = base - 118 - 70 * Math.abs(grain.x)
      const glow = g.createRadialGradient(x + w / 2, y, 0, x + w / 2, y, 34)
      const hue = 250 + 50 * grain.x * 2
      glow.addColorStop(0, `hsla(${hue},95%,85%,${.9 * light})`); glow.addColorStop(.25, `hsla(${hue},85%,65%,${.4 * light})`); glow.addColorStop(1, 'transparent')
      g.fillStyle = glow; g.fillRect(x + w / 2 - 34, y - 34, 68, 68)
      g.fillStyle = `hsla(${hue},80%,68%,${.3 * light})`
      g.beginPath(); g.moveTo(x, base + 95); g.bezierCurveTo(x + w * .3, base + 95, x + w * .25, base - 95, x + w / 2, base - 95); g.bezierCurveTo(x + w * .75, base - 95, x + w * .7, base + 95, x + w, base + 95); g.fill()
    }
    g.globalCompositeOperation = 'source-over'
    g.fillStyle = '#ece7f6'; g.fillRect(head * W - 1, base - 112, 2, 224)
    g.font = '24px Inter,sans-serif'; g.textAlign = head > .9 ? 'right' : 'left'; g.fillText('now', head * W + (head > .9 ? -8 : 8), base + 122)
  }
  function plan() {
    if (!running) return
    const ahead = context.currentTime + .12
    while (next < ahead) {
      const wild = knobs.texture.turn, size = knobs.size.value / 1000 * (1 + wild * (Math.random() - .5)), density = knobs.density.value
      const length = sound.duration, x = wild * (Math.random() - .5), level = 1 - .5 * wild * Math.random()
      const at = next - from - knobs.position.value / 1000 - size - wild * 1.2 * Math.random()
      if (at + size > 0) {   // before the first note there is nothing to take
        const source = context.createBufferSource(), fade = context.createGain(), side = context.createStereoPanner()
        source.buffer = sound; source.loop = true
        fade.gain.setValueCurveAtTime(shape.map(v => v * level * .9 / Math.sqrt(Math.max(1, density))), next, size)
        side.pan.value = x * 2
        source.connect(fade).connect(side).connect(out)
        source.start(next, ((at % length) + length) % length); source.stop(next + size)
        grains.push({ time: next, at, size, level, x })
      }
      next += knobs.size.value / 1000 / density * (1 + wild * (Math.random() - .5))
    }
    draw()
    requestAnimationFrame(plan)
  }
  const shape = Float32Array.from({ length: 65 }, (_, i) => Math.sin(Math.PI * i / 64) ** 2)
  async function start() {
    context ||= new (window.AudioContext || window.webkitAudioContext)()
    await context.resume()
    if (!sound) {
      sound = await context.decodeAudioData(Uint8Array.from(atob(window.trumpet), c => c.charCodeAt(0)).buffer)
      const data = sound.getChannelData(0), step = Math.floor(data.length / 200)
      wave = Array.from({ length: 200 }, (_, i) => { let m = 0; for (let k = 0; k < step; k += 4) m = Math.max(m, Math.abs(data[i * step + k])); return m })
      const top = Math.max(...wave); wave = wave.map(v => Math.max(.02, v / top))
    }
    out = context.createGain(); out.gain.value = .8; out.connect(context.destination)
    grains.length = 0; from = context.currentTime + .05; next = from; running = true
    button.textContent = 'Stop'; plan()
  }
  function halt() { if (!running) return; running = false; out.gain.setTargetAtTime(0, context.currentTime, .03); button.textContent = 'Break the trumpet'; draw() }
  button.onclick = () => { if (running) halt(); else { stop(); start().catch(() => { button.textContent = 'This browser cannot play it' }) } }
  document.addEventListener('visibilitychange', () => { if (document.hidden) halt() })
  for (const k of Object.values(knobs)) k.show()
  return { stop: halt }
})()

// The parts of MAIN, in the plugin's own measures: 1440 x 720.
const spots = [
  ['Logo and name', 30, 6, 384, 62, 'Opens the panel with the version, this manual and the ways to reach us.', 'panel'],
  ['Preset', 466, 6, 388, 62, 'The preset in use. Click its name for the whole list, or an arrow for the next one.', 'presets'],
  ['SAVE', 862, 14, 66, 48, 'Saves all your settings as a preset of your own.', 'presets'],
  ['SYNC', 954, 14, 70, 48, 'Puts grains, movements and LFOs on the grid of the song.', 'sync'],
  ['MAIN, ADV, FX', 1070, 14, 250, 48, 'The three views. MAIN to play, ADV to go deeper, FX for what comes after the grains.', 'adv'],
  ['Gear', 1354, 14, 52, 48, 'The size of the window and how the nebula is drawn.', 'hands'],
  ['Nebula', 130, 88, 1180, 310, 'Your sound, as gas and light. Every grain that starts is in there.', 'sky'],
  ['SIZE', 176, 420, 120, 168, 'How long each grain lasts.', 'main'],
  ['DENSITY', 418, 420, 120, 168, 'How many grains sound at once: separate dots, or a thick cloud.', 'main'],
  ['POSITION', 661, 420, 120, 168, 'How far back in the recording the grains are taken.', 'main'],
  ['PITCH', 904, 420, 120, 168, 'Moves the whole processed sound up or down.', 'main'],
  ['TEXTURE', 1146, 420, 120, 168, 'Disorder: place, length, moment. The only thing in gold.', 'main'],
  ['PANIC', 24, 610, 66, 84, 'Silence, now. Settings stay as they are.', 'main'],
  ['FREEZE', 144, 612, 142, 60, 'Holds the sound, or loops it, until you press again.', 'freeze'],
  ['MIX', 300, 612, 1000, 60, 'From the dry sound to the processed sound.', 'main'],
  ['BYPASS', 1348, 610, 72, 84, 'Lets the track through untouched.', 'main'],
]
{
  const map = one('#map'), pictured = one('.window', map), said = one('.said', map), row = one('.names', map), pairs = []
  const choose = i => {
    const [name, , , , , text, more] = spots[i]
    pairs.forEach(([spot, b], k) => { spot.classList.toggle('on', k === i); b.setAttribute('aria-pressed', k === i) })
    said.replaceChildren(make('h3', { textContent: name }), make('p', { textContent: text + ' ' }))
    if (more !== 'main') said.lastChild.append(make('a', { href: '#' + more, textContent: 'Read more' }))
  }
  spots.forEach(([name, x, y, w, h], i) => {
    const spot = make('button', { type: 'button', className: 'spot', tabIndex: -1, onclick: () => choose(i) })
    spot.setAttribute('aria-hidden', 'true')
    Object.assign(spot.style, { left: x / 14.4 + '%', top: y / 7.2 + '%', width: w / 14.4 + '%', height: h / 7.2 + '%' })
    const b = make('button', { type: 'button', textContent: name, onclick: () => choose(i) })
    b.setAttribute('aria-pressed', 'false')
    pictured.append(spot); row.append(b); pairs.push([spot, b])
  })
}

// The same sound in the nebula, with one knob low, then high.
{
  const box = one('#compare'), view = one('.sky', box), text = one('p', box)
  const words = {
    size: ['Short grains. The gas breaks into small, busy shapes.', 'Long grains. The gas gathers into wide, slow masses.'],
    density: ['Few grains. The gas glows less, and rests between two of them.', 'Many grains. More matter, tighter and busier.'],
    position: ['Grains read the present, so the light sits at the right.', 'Grains read four seconds back, and the light moves to the left, towards the past.'],
    texture: ['Everything in its place. The gas is calm.', 'Disorder. The gas is torn into threads.'],
  }
  let sky = 'size', end = 'low'
  const show = () => {
    for (const b of all('button', box)) b.setAttribute('aria-pressed', b.dataset.sky ? b.dataset.sky === sky : b.dataset.end === end)
    text.textContent = words[sky][+(end === 'high')]
    const src = `img/sky-${sky}-${end}.webp`
    let picture = all('img', view).find(i => i.getAttribute('src') === src)
    if (!picture) { picture = make('img', { src, alt: '', className: 'off' }); view.append(picture) }
    const reveal = () => { if (src === `img/sky-${sky}-${end}.webp`) for (const i of all('img', view)) i.classList.toggle('off', i !== picture) }
    picture.decode().then(reveal, reveal)
  }
  for (const b of all('button', box)) b.onclick = () => { sky = b.dataset.sky || sky; end = b.dataset.end || end; show() }
  show()
}

// The length of notes.
{
  const tempo = one('#tempo'), body = one('#notes tbody')
  const time = s => s >= 1 ? s.toFixed(2) + ' s' : (1000 * s).toFixed(s < .1 ? 1 : 0) + ' ms'
  const show = () => {
    const beat = 60 / Math.min(400, Math.max(20, +tempo.value || 120))
    body.replaceChildren(...[['1/64', 1 / 16], ['1/32', 1 / 8], ['1/16', 1 / 4], ['1/8', 1 / 2], ['1/4', 1], ['1/2', 2], ['1 BAR', 4], ['2 BARS', 8], ['4 BARS', 16]].map(([name, quarters]) => {
      const tr = make('tr'), both = quarters > 1 / 16 && quarters < 4
      tr.append(make('th', { scope: 'row', textContent: name }), make('td', { textContent: time(quarters * beat) }),
        make('td', { textContent: both ? time(1.5 * quarters * beat) : '' }), make('td', { textContent: both ? time(quarters * beat * 2 / 3) : '' }))
      return tr
    }))
  }
  tempo.oninput = show; show()
}

// Presets by source, and the list of settings by word.
{
  const items = all('.presets li'), box = one('#tags')
  for (const tag of ['DRUMS', 'GUITAR', 'KEYS', 'VOCALS', 'PADS', 'TEXTURES']) {
    const b = make('button', { type: 'button', textContent: tag })
    b.setAttribute('aria-pressed', 'false')
    b.onclick = () => {
      const on = b.getAttribute('aria-pressed') !== 'true'
      for (const other of box.children) other.setAttribute('aria-pressed', on && other === b)
      for (const li of items) li.classList.toggle('dim', on && !li.dataset.tags.split(' ').includes(tag))
    }
    box.append(b)
  }
  const find = one('#find'), rows = all('tr[data-kind]').map(tr => [tr, (tr.textContent + ' ' + one('.group', tr.parentElement).textContent).toLowerCase()])
  find.oninput = () => {
    const words = find.value.toLowerCase().split(/\s+/).filter(Boolean)
    let count = 0
    for (const [tr, text] of rows) { tr.hidden = !words.every(w => text.includes(w)); count += !tr.hidden }
    for (const body of all('.all tbody')) body.hidden = !all('tr[data-kind]:not([hidden])', body).length
    one('#found').textContent = words.length ? count ? `${count} found` : 'Nothing by that name. Try a simpler word.' : ''
  }
}
