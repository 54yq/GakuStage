import assert from 'node:assert/strict'
import { performerOptions, faceName, stageCharacters } from '../frontend/stage-characters.js'

function names(...labels) {
  const people = labels.map((label, index) => ({ label, id: -95024 + index }))
  const options = performerOptions(people)
  assert.deepEqual(options.map(o => o.id), people.map(p => p.id))
  assert.deepEqual(people.map(p => p.label), labels)
  return options.map(o => o.label)
}

assert.deepEqual(names('hkne | CampusActorController[2]', 'ttmr | CampusActorController[1]',
  'kllj | CampusActorController[0]'), ['冰渡香名江', '月村手毬', '葛城莉莉娅'])
for (const [code, name] of Object.entries(stageCharacters)) {
  for (const label of [code, 'mdl_chr_' + code + '-base-0000_face.prefab',
    'chr_' + code + '(Clone)', code + ' | GakuActors[1] | preset:自定义']) {
    assert.deepEqual(names(label), [name])
  }
  assert.equal(faceName(code), name)
}
assert.deepEqual(names('hski | CampusActorController[1]', 'hski | GakuActors[0] | preset:花海咲季 · 初',
  'hski | GakuActors[1] | preset:制服'), ['花海咲季', '花海咲季 · 初', '花海咲季 · 制服'])
assert.deepEqual(names('fktn', 'fktn', 'fktn'), ['藤田琴音 1', '藤田琴音 2', '藤田琴音 3'])
assert.deepEqual(names('gakuactors | GakuActors[0] | preset:我的角色', 'mdl_chr_zzzz-base-0000_face',
  'CampusActorController[4]', null, 'ttmr | GakuActors[1] | preset:mdl_chr_hski-base-0000_body'),
  ['我的角色', '摄影角色 1', '摄影角色 2', '摄影角色 3', '月村手毬'])
assert.deepEqual(names('External_樋口円香_-83430', 'External_大崎甘奈_-79864', 'hkne | CampusActorController[2]'),
  ['樋口円香', '大崎甘奈', '冰渡香名江'])
assert.deepEqual(names('External_Model_A_2_17', 'External_Model_A_2_-8', 'External_カナ_4'),
  ['Model_A_2 1', 'Model_A_2 2', 'カナ'])
assert.deepEqual(names('External_C:/model_9', 'External_未知_bad', 'External__9'),
  ['摄影角色 1', '摄影角色 2', '摄影角色 3'])
assert.equal(faceName('cmmn'), '共用表情')
assert.equal(faceName('zzzz', 2), '表情方案 3')
console.log('Character labels passed for', Object.keys(stageCharacters).length, 'characters')
