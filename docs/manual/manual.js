// Dark or light pages: what the reader chose, or else what their system prefers.
const page = document.documentElement, wants = matchMedia("(prefers-color-scheme: dark)")
const kept = value => { try { return value ? localStorage.setItem("pages", value) : localStorage.getItem("pages") } catch {} }
const isDark = () => (page.dataset.pages || (wants.matches ? "dark" : "light")) === "dark"
const choice = kept()
if (choice === "dark" || choice === "light") page.dataset.pages = choice

addEventListener("DOMContentLoaded", () => {
  const button = document.querySelector(".light"), name = button.querySelector("span")
  const say = () => name.textContent = isDark() ? "Light pages" : "Dark pages"
  button.addEventListener("click", () => { kept(page.dataset.pages = isDark() ? "light" : "dark"); say() })
  wants.addEventListener("change", say)
  button.hidden = false
  say()
})
