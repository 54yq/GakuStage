import assert from 'node:assert/strict'
import { createModelScale } from '../frontend/model-scale.js'

// This control uses only native form elements. No browser or game process is
// needed to exercise snapshot replacement and command routing.
class Element {
  children = []
  append(...nodes) { this.children.push(...nodes) }
  replaceChildren(...nodes) { this.children = nodes }
  setAttribute(name, value) { this[name] = value }
  get valueAsNumber() { return this.value === '' ? NaN : Number(this.value) }
  get validity() { return { valid: this.valueAsNumber >= +this.min && this.valueAsNumber <= +this.max } }
  blur() { document.activeElement = null; this.onblur?.() }
}
globalThis.document = { createElement: () => new Element() }
const host = new Element()
const calls = []
const render = createModelScale(host, (method, params) => {
  assert.equal(method, 'stage.performance.set')
  calls.push(params)
})
const [row] = host.children
const status = (actor, percent, manual = false) => ({ modelScale: { actor, percent, manual, min: 26.06693, max: 399.998 } })
const scene = {
  activeStageId: 'main', presetCast: [-234, -45],
  actorFineTuning: [status(-234, 72.7065), status(-45, 102.2214)]
}
render({}, 0)
assert(row.hidden)
render({ ...scene, actorFineTuning: [{}] }, 0)
assert(row.hidden)
render({ ...scene, presetCast: [0] }, 0)
assert(row.hidden)
render({ ...scene, presetCast: [-45] }, 0)
assert(row.hidden)
render(scene, 0)
assert(!row.hidden)
const [label, values, buttons] = row.children
const [slider, number] = values.children
const [original, automatic] = buttons.children
assert.equal(slider.value, '72.71')
assert.equal(number.value, '72.71')
assert.equal(number.min, '26.07')
assert.equal(slider.max, '399.99')
assert.equal(label.children[1].textContent, '自动')
const check = (slot, actor, value) => assert.deepEqual(calls.splice(0), [{target: 'modelScale', slot, actor, value}])

original.onclick()
check(0, -234, 100)
assert.equal(number.value, '100')
assert.equal(label.children[1].textContent, '手动')
automatic.onclick()
check(0, -234, 0)
render(scene, 0)
document.activeElement = number
number.value = '96.87'
render(scene, 0)
assert.equal(number.value, '96.87')
number.onchange()
check(0, -234, 96.87)
number.blur()
for (const invalid of ['', '0', '401', 'NaN', '-5']) {
  number.value = invalid
  number.onchange()
  assert.equal(number.value, '72.71')
}
assert.equal(calls.length, 0)
number.value = '83'
number.onkeydown({ key: 'Escape' })
assert.equal(number.value, '72.71')

const wait = () => new Promise(resolve => setTimeout(resolve, 75))
function drag(input, value) {
  input.value = String(value)
  input.oninput()
}
for (const value of [91, 92, 93]) drag(slider, value)
render(scene, 0)
assert.equal(number.value, '93')
await wait()
check(0, -234, 93)
drag(slider, 94.25)
slider.onchange()
await wait()
check(0, -234, 94.25)
drag(slider, 95)
render(scene, 1)
slider.onchange()
original.onclick()
await wait()
assert.equal(calls.length, 0)
const other = row.children[1].children[0]
assert.equal(other.value, '102.22')
drag(other, 101)
other.onchange()
check(1, -45, 101)
drag(other, 105)
render({ ...scene, activeStageId: 'other' }, 1)
other.onchange()
assert.equal(calls.length, 0)
render(scene, 1, true)
assert(row.hidden)
console.log('External model size control passed')
