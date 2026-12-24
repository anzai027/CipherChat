"use strict"
const $ = key => document.getElementById(key)
const webp = key => "screenshots/" + key + ".webp"
const count = rounds.length
const files = { ...gallery, ...extended.gallery }
const clips = [...films, ...(extended.clips || [])]
const extra = extended.matrix || {}
const node = (type, value, style) => {
    const item = document.createElement(type)
    if (value != null) item.textContent = value
    if (style) item.className = style
    return item
}
function button(label, action, style) {
    const item = node("button", label, style)
    item.type = "button"
    item.onclick = action
    return item
}
function options(key, names, index, action) {
    const item = $(key)
    item.replaceChildren(...names.map((label, i) => new Option(label, String(i))))
    item.selectedIndex = index
    item.onchange = () => action(item.selectedIndex)
}
function tabs(key, names, index, action) {
    const group = $(key)
    function choose(id) {
        Array.from(group.children).forEach((item, i) => item.setAttribute("aria-pressed", String(i === id)))
    }
    group.replaceChildren(...names.map((name, i) => button(name, () => {
        choose(i)
        action(i)
    })))
    choose(index)
}
function link(title, path) {
    const item = node("a", title)
    item.href = path
    item.target = "_blank"
    item.rel = "noopener"
    return item
}
function tile(list, i, lazy = true) {
    const [label, path] = list[i]
    const item = button("", () => zoom(list, i), "tile")
    const art = new Image()
    art.loading = lazy ? "lazy" : "eager"
    art.src = path
    art.alt = label
    item.setAttribute("aria-label", "放大查看 " + label)
    item.append(node("span", label, "title"), art)
    return item
}

let images = []
let at = 0
const dialog = $("viewer")
const picture = $("picture")
function enlarge(actual) {
    $("stage").classList.toggle("full", actual)
    $("zoom").textContent = actual ? "适应窗口" : "原尺寸"
    $("stage").scrollTo(0, 0)
}
function zoom(list, index) {
    images = list
    at = (index + list.length) % list.length
    const [name, src] = list[at]
    $("caption").textContent = name
    $("pixels").textContent = ""
    $("source").href = src
    picture.onload = () => {
        $("pixels").textContent = (at + 1) + " / " + list.length + "　" + picture.naturalWidth + " × " + picture.naturalHeight
    }
    picture.alt = name
    picture.src = src
    enlarge(false)
    if (!dialog.open) dialog.showModal()
}
$("prev").onclick = () => zoom(images, at - 1)
$("next").onclick = () => zoom(images, at + 1)
$("close").onclick = () => dialog.close()
picture.onclick = $("zoom").onclick = () => enlarge(!$("stage").classList.contains("full"))
dialog.onclick = e => {
    if (e.target === dialog || e.target === $("stage")) dialog.close()
}
dialog.onkeydown = e => {
    if (e.key === "ArrowRight" || e.key === "ArrowLeft") {
        e.preventDefault()
        zoom(images, at + (e.key === "ArrowRight" ? 1 : -1))
    }
}

let mode = 0
let layout = 0
const subjects = compare.map(() => 0)
function redraw() {
    const [scene, before, after, note] = compare[mode][subjects[mode]]
    const names = mode ? ["浅色", "深色"] : ["重构前", "重构后"]
    const list = [before, after].map((key, i) => [names[i] + " · " + scene, webp(key)])
    const place = $("pair")
    $("note").textContent = note
    $("hint").textContent = layout ? "拖动分界线，或用左右键调节" : "点图放大 · 左右键切换"
    if (!layout) {
        place.replaceChildren(tile(list, 0, false), tile(list, 1, false))
        return
    }
    const wipe = node("div", null, "wipe")
    const handle = node("div", null, "blend")
    const labels = node("div", null, "under")
    list.forEach(([label, path], i) => {
        labels.append(button(label + " ↗", () => zoom(list, i)))
        const photo = new Image()
        photo.src = path
        photo.alt = label
        handle.append(photo)
    })
    const scroll = node("input")
    scroll.type = "range"
    scroll.min = "0"
    scroll.max = "100"
    scroll.value = "50"
    scroll.setAttribute("aria-label", "对比分界线")
    scroll.oninput = () => handle.style.setProperty("--edge", scroll.value + "%")
    handle.append(node("span"), scroll)
    wipe.append(labels, handle)
    place.replaceChildren(wipe)
}
function loadMode(i) {
    mode = i
    options("subject", compare[i].map(x => x[0]), subjects[i], j => {
        subjects[mode] = j
        redraw()
    })
    redraw()
}
tabs("modes", ["重构前后", "深浅主题"], 0, loadMode)
tabs("layouts", ["并排", "滑动"], 0, i => { layout = i; redraw() })
loadMode(0)

const video = $("video")
let rate = 1
function showClip(index) {
    const [name, path, caption, poster] = clips[index]
    video.pause()
    video.poster = webp(poster)
    video.src = path
    video.defaultPlaybackRate = rate
    video.playbackRate = rate
    video.setAttribute("aria-label", name)
    $("movie").href = path
    $("summary").textContent = caption
    Array.from($("clips").children).forEach((item, i) => item.setAttribute("aria-pressed", String(index === i)))
}
clips.forEach(([name], i) => {
    const item = button(name, () => {
        showClip(i)
        video.play().catch(() => {})
    })
    item.prepend(node("span", String(i + 1).padStart(2, "0")))
    $("clips").append(item)
})
tabs("rates", ["原速", "½×", "¼×"], 0, index => {
    rate = [1, .5, .25][index]
    video.playbackRate = rate
    video.defaultPlaybackRate = rate
})
showClip(0)

const sections = Object.keys(files)
const available = Object.entries(files).flatMap(([category, list]) =>
    list.map(([label, url]) => [label, url.includes(".") ? url : webp(url), category]))
let limit = 9
function browse(reset) {
    if (reset) limit = 9
    const term = $("query").value.trim().toLowerCase()
    const part = $("category").selectedIndex
    const hits = available.filter(([label, path, category]) =>
        term ? (category + " " + label).toLowerCase().includes(term) : !part || category === sections[part - 1])
    $("count").textContent = hits.length + " 张运行画面"
    $("grid").replaceChildren(...hits.slice(0, limit).map((entry, i) => tile(hits, i)))
    if (!hits.length) $("grid").append(node("p", "没有符合的界面。可以换个词，或清空搜索框。"))
    $("more").hidden = hits.length <= limit
}
options("category", ["全部界面", ...sections], 0, () => { $("query").value = ""; browse(true) })
$("query").oninput = () => { $("category").selectedIndex = 0; browse(true) }
$("more").onclick = () => { limit += 12; browse(false) }
browse(true)
const sizes = Object.keys(extra)
if (sizes.length) {
    const draw = i => {
        const list = extra[sizes[i]]
        $("matrix").replaceChildren(...list.map((row, j) => tile(list, j)))
    }
    $("scale").hidden = false
    tabs("dpi", sizes.map(x => x + "%"), 0, draw)
    draw(0)
}

const criteria = ["布局比例", "气泡排版", "头像和列表", "壁纸配色", "图标控件", "交互动画", "深浅主题", "一致性", "窗口适配", "可访问性和性能"]
const maxima = [15, 15, 10, 10, 10, 10, 10, 5, 5, 10]
const ordinal = i => "第 " + String(i + 1).padStart(2, "0") + " 轮"
function review(i) {
    const row = rounds[i]
    const shots = row.gallery.map(([label, path]) => [label, webp(path)])
    $("round").selectedIndex = i
    $("previous").disabled = !i
    $("following").disabled = i === count - 1
    $("position").textContent = (i + 1) + " / " + count + "　·　" + shots.length + " 张"
    $("revision").replaceChildren(...row.pair.map(j => tile(shots, j)))
    $("extra").replaceChildren(...shots.map(([label], j) => button(label, () => zoom(shots, j))))
    const record = node("ul")
    row.notes.slice(0, -1).forEach(line => record.append(node("li", line)))
    $("journal").replaceChildren(record)
    const grid = node("div")
    row.scores.forEach((s, j) => {
        const line = node("p", criteria[j])
        line.append(node("strong", s + " / " + maxima[j]))
        grid.append(line)
    })
    $("rating").replaceChildren(grid, node("p", "自评 " + row.scores.reduce((a, b) => a + b) + " / 100。" + row.notes.at(-1)))
}
options("round", rounds.map((row, i) => ordinal(i) + " · " + row.title), 0, review)
$("previous").onclick = () => review($("round").selectedIndex - 1)
$("following").onclick = () => review($("round").selectedIndex + 1)
review(0)

const total = new Set(available.map(entry => entry[1]))
rounds.forEach(row => row.gallery.forEach(([label, name]) => total.add(webp(name))))
compare.flat().forEach(([scene, a, b]) => { total.add(webp(a)); total.add(webp(b)) })
Object.values(extra).flat().forEach(([label, path]) => total.add(path))
for (const [n, caption] of [[count, "轮实机迭代"], [total.size, "张运行截图"], [clips.length, "段交互实录"]]) {
    const block = node("div", null, "stat")
    block.append(node("strong", String(n)), caption)
    $("headline").append(block)
}
for (const [title, description] of findings) {
    const article = node("article")
    article.append(node("h3", title), node("p", description))
    $("findings").append(article)
}
for (const line of extended.validation || validation) $("checks").append(node("p", line))
$("method").textContent = method
const table = node("table")
const header = table.createTHead().insertRow()
for (const label of ["本机操作", "点击", "弹层", "菜单", "换页", "技术词", "多余常驻按钮", "另计的操作"]) {
    const th = node("th", label)
    th.scope = "col"
    header.append(th)
}
const data = table.createTBody()
for (const entries of flow) {
    const row = data.insertRow()
    entries.forEach(value => row.append(node("td", String(value))))
}
$("table").append(table)
for (const line of limits) $("limits").append(node("li", line))
for (const [label, path] of [...links, ...(extended.links || [])]) $("links").append(link(label + " ↗", path))
$("stamp").textContent = extended.build || "CipherChat · refactor/desktop-premium-ui · Windows 实测"
const nav = Array.from(document.querySelectorAll("nav a"))
function update() {
    const active = nav.filter(item => document.querySelector(item.hash).getBoundingClientRect().top < 160)
    const current = active.at(-1) || nav[0]
    nav.forEach(item => {
        if (item === current) item.setAttribute("aria-current", "location")
        else item.removeAttribute("aria-current")
    })
}
window.addEventListener("scroll", update, { passive:true })
update()
