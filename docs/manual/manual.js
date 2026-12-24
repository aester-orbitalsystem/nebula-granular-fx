// What the reader chose, or else what their system prefers: dark or light pages, French or English.
const page = document.documentElement, wants = matchMedia("(prefers-color-scheme: dark)")
const kept = (name, value) => { try { return value ? localStorage.setItem(name, value) : localStorage.getItem(name) } catch {} }
const isDark = () => (page.dataset.pages || (wants.matches ? "dark" : "light")) === "dark"
const shade = kept("pages"), language = kept("language")
if (shade === "dark" || shade === "light") page.dataset.pages = shade

const show = to => {
  page.lang = to
  document.title = to === "fr" ? "Le manuel de Nebula FX" : "The Nebula FX manual"
}
// A link to a page decides first.
const linked = /^#(fr-)?p\d/.exec(location.hash)
show(linked ? (linked[1] ? "fr" : "en") : language === "fr" || language === "en" ? language : /^fr/i.test(navigator.language) ? "fr" : "en")

addEventListener("DOMContentLoaded", () => {
  const all = document.querySelectorAll(".light")
  const say = () => all.forEach(b => b.querySelector("span").textContent = isDark() ? b.dataset.light : b.dataset.dark)
  all.forEach(b => b.addEventListener("click", () => { kept("pages", page.dataset.pages = isDark() ? "light" : "dark"); say() }))
  document.querySelectorAll(".language").forEach(b => b.addEventListener("click", () => { show(page.lang === "fr" ? "en" : "fr"); kept("language", page.lang) }))
  wants.addEventListener("change", say)
  document.querySelectorAll(".choices").forEach(p => p.hidden = false)
  say()
})
