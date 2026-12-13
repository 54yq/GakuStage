import { readFile, readdir } from 'node:fs/promises'
import assert from 'node:assert/strict'
import { loadTrackCatalog } from '../frontend/track-catalog.js'
const [, , panel, source] = process.argv
const bytes = await readFile(panel+'/tracks.bin')
const files = (await readdir(source)).filter(x=>x.endsWith('.tracks.json'))
assert(files.length)
for (const mode of [206,200,404]) {
  globalThis.fetch = async (url,opts)=>{
    if (url !== './tracks.bin') {
      assert.equal(mode,404)
      return new Response(await readFile(source+'/'+url.slice(2)))
    }
    const [a,b]=opts.headers.Range.slice(6).split('-').map(Number)
    return new Response(mode===206?bytes.subarray(a,b+1):bytes,{status:mode})
  }
  for (const file of files) {
    const data = await loadTrackCatalog(file.slice(0,-12),new AbortController().signal)
    assert.deepEqual(data,JSON.parse(await readFile(source+'/'+file)))
  }
  console.log(mode,files.length)
}
