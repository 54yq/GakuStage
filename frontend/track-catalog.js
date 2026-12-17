// Fixed header lets the WebView request a single compressed member.
// Some local resource handlers ignore Range and return the whole file.
export async function loadTrackCatalog(id, signal) {
  const size = 16384
  const get = async (start, end) => {
    const response = await fetch(id.startsWith('tln_live_')?'./ending-tracks.bin':'./tracks.bin', { signal, headers: { Range: 'bytes=' + start + '-' + end } })
    if (!response.ok) throw new Error('无法读取轨道资源库')
    const bytes = new Uint8Array(await response.arrayBuffer())
    if (response.status === 206 && bytes.length !== end - start + 1) throw new Error('轨道数据不完整')
    return { bytes, full: response.status !== 206 }
  }
  try {
    const first = await get(0, size - 1)
    const index = JSON.parse(new TextDecoder().decode(first.bytes.subarray(0, size)))
    if (index.version !== 1 || !Object.hasOwn(index.entries, id)) throw new Error('无对应轨道')
    const [offset, length] = index.entries[id]
    if (!Number.isSafeInteger(offset) || !Number.isSafeInteger(length) || offset < size ||
        length <= 0 || length > 16777216) throw new Error('无效轨道索引')
    const block = first.full ? first : await get(offset, offset + length - 1)
    const packed = block.full ? block.bytes.subarray(offset, offset + length) : block.bytes
    if (packed.length !== length) throw new Error('轨道数据不完整')
    const stream = new Response(packed).body.pipeThrough(new DecompressionStream('gzip'))
    return await new Response(stream).json()
  } catch (err) {
    if (signal.aborted) throw err
    const legacy = await fetch('./' + encodeURIComponent(id) + '.tracks.json', { signal })
    if (!legacy.ok) throw new Error('没有随面板发布轨道清单')
    return legacy.json()
  }
}
