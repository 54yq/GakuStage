import { PackageFiles, type Package } from './ExternalShow'
import * as React from 'react'
import { createPortal } from 'react-dom'
import { requestStage } from './app.js'

interface ExternalStagePreset {
  id: string
  name: string
  subtitle: string
  source: 'builtin' | 'imported'
  fileName: string
}

const STAGE_PRESETS: ReadonlyArray<ExternalStagePreset> = [
  {
    id: 'meni-shuki-rush',
    name: 'Meni Shuki Rush',
    subtitle: '示例演出 · 独立时间轴',
    source: 'builtin',
    fileName: 'meni-shuki-rush-scene.bundle',
  },
]

export function ExternalStagePage({
  library,
  packages,
  command,
  status,
  activeStageId,
  switching,
}: {
  library: Package[]
  packages: string[] | null
  command: (action: string, fields?: { value?: string | boolean }) => Promise<boolean>
  status: number
  activeStageId: string
  switching: boolean
}) {
  const [importNotice, setImportNotice] = React.useState('')
  const [importing, setImporting] = React.useState(false)
  const [filter, setFilter] = React.useState<'ALL' | 'builtin' | 'imported'>('ALL')
  const [search, setSearch] = React.useState('')

  const presets: ExternalStagePreset[] = [
    ...STAGE_PRESETS,
    ...(packages ?? []).map((fileName): ExternalStagePreset => ({
      id: fileName,
      name: library.find(p=>fileName===p.id+'/'+p.performance)?.name || fileName.replace(/\.(bundle|unity3d)$/i, ''),
      subtitle: library.some(p=>fileName===p.id+'/'+p.performance)?'整套演出':'独立场景',
      source: 'imported',
      fileName,
    })),
  ]

  const loaded = status === 1
  const loading = status === 2
  const failed = status === -1

  const builtinCount = presets.filter((item) => item.source === 'builtin').length
  const importedCount = presets.filter((item) => item.source === 'imported').length
  const needle = search.trim().toLowerCase()
  const filteredPresets = presets.filter((item) =>
    (filter === 'ALL' || item.source === filter) &&
    (!needle || item.name.toLowerCase().includes(needle) || item.fileName.toLowerCase().includes(needle)),
  )

  const handleImport = async () => {
    if (importing) return
    setImporting(true)
    setImportNotice('')
    try {
      await requestStage('stage.packages.beginImport')
      for (;;) {
        const result = await requestStage('stage.packages.pollImport')
        if (result.state === 'pending') {
          await new Promise((resolve) => window.setTimeout(resolve, 200))
          continue
        }
        if (result.state === 'accepted') {
          if (await command('externalStage.importBundle')) setImportNotice('舞台包已导入。')
        } else if (result.state === 'failed') {
          setImportNotice(result.message || '无法导入舞台包')
        }
        break
      }
    } catch (error) {
      setImportNotice(error instanceof Error ? error.message : '无法导入舞台包')
    } finally {
      setImporting(false)
    }
  }

  const [pending, setPending] = React.useState('')
  async function loadPreset(action: 'mount' | 'play', preset: ExternalStagePreset) {
    setPending(action + preset.id)
    try {
      await command('externalStage.' + action, {value: action === 'mount' && preset.source === 'builtin' ? '' : preset.fileName})
    } finally { setPending('') }
  }
  const handleMountClick = (preset: ExternalStagePreset) => {
    const isCurrentMounted = loaded && activeStageId === preset.fileName
    if (isCurrentMounted) {
      void command('externalStage.enable', { value: false })
      return
    }
    void loadPreset('mount', preset)
  }

  const statusBadge = failed
    ? <span className="badge badge-danger">接入失败</span>
    : loaded
      ? <span className="badge badge-success" role="status">已接入</span>
      : loading
        ? <span className="badge badge-primary">正在切换舞台</span>
        : <span className="badge badge-muted">未接入外部舞台</span>

  return (
    <div className="stage-stack" data-testid="external-stage-page">
      {createPortal(packages == null ? '…' : presets.length, document.getElementById('nav-external-badge')!)}
      {createPortal(
        <>
          <div className="chips">
            <button className={`chip${filter === 'ALL' ? ' chosen' : ''}`} type="button" onClick={() => setFilter('ALL')}>
              全部 <span className="count">{presets.length}</span>
            </button>
            <button className={`chip${filter === 'builtin' ? ' chosen' : ''}`} type="button" onClick={() => setFilter('builtin')}>
              示例 <span className="count">{builtinCount}</span>
            </button>
            <button className={`chip${filter === 'imported' ? ' chosen' : ''}`} type="button" onClick={() => setFilter('imported')}>
              已导入 <span className="count">{importedCount}</span>
            </button>
          </div>
          <div className="libraryTools">
            <div className="btn-row">
              <button type="button" className="btn btn-outline btn-sm" onClick={()=>void command('externalStage.importBundle')}>刷新目录</button>
              <button
                className="btn btn-outline btn-sm"
                type="button"
                disabled={!packages}
                onClick={() => void command('externalStage.openFolder')}
              >
                打开目录
              </button>
              <button
                className="btn btn-outline btn-sm"
                type="button"
                disabled={!packages || importing}
                onClick={() => void handleImport()}
              >
                {importing ? '导入中…' : '导入舞台包'}
              </button>
              <button
                className="btn btn-danger btn-sm"
                type="button"
                disabled={!packages || !loaded || switching}
                onClick={() => void command('externalStage.enable', { value: false })}
              >
                卸载舞台
              </button>
            </div>
            <div className="search">
              <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" aria-hidden="true"><circle cx="10.5" cy="10.5" r="7.5"/><path d="m16 16 5 5"/></svg>
              <input
                type="search"
                value={search}
                onChange={(event) => setSearch(event.target.value)}
                aria-label="搜索外部舞台"
                placeholder="搜索外部舞台名称或文件名"
              />
            </div>
          </div>
        </>,
        document.getElementById('external-tools')!
      )}
      {createPortal(
        <h2 className="libraryHeading">外部舞台<span className="libraryCount">{packages == null ? '…' : filteredPresets.length}</span></h2>,
        document.getElementById('external-heading')!
      )}
      <div className="panel-card">
        <div className="externalIntro">
          {statusBadge}
          <p className="muted">解包后选择 stage.json 导入整套演出，也可以只导入 Unity 场景。</p>
        </div>
        {importNotice && <p className="notice" style={{ marginBottom: 12 }}>{importNotice}</p>}
        {failed && (
          <p role="alert" className="notice notice-danger" style={{ marginBottom: 12 }}>
            舞台载入失败，请查看 GakuLoader 日志。
          </p>
        )}

        {!filteredPresets.length && <div className="empty">没有匹配的外部舞台</div>}
        <div className="externalTiles">
          {filteredPresets.map((preset) => {
            const isSelected = activeStageId === preset.fileName
            const isMounted = isSelected && loaded
            const isMounting = isSelected && loading
            const isBuiltin = preset.source === 'builtin'
            const playable = library.some(p=>isBuiltin ? p.id==='meni-shuki-rush' && p.performance==='Scenes/'+preset.fileName :
              p.performance && preset.fileName===p.id+'/'+p.performance)
            return (
              <article key={preset.id} className={`externalTile${isMounted ? ' active' : ''}`}>
                <div className={isBuiltin?'externalArt example':'externalArt'}>
                  <svg width="68" height="68" viewBox="0 0 64 64" fill="none" stroke="currentColor" strokeWidth="1.4" aria-hidden="true">
                    <path d="M4 24 32 10 60 24 32 38Z M4 33 32 47 60 33 M4 42 32 56 60 42"/>
                  </svg>
                  <span className="badge">{isBuiltin ? '示例' : '已导入'} · {isMounted?'已接入':isMounting?'接入中':'已就绪'}</span>
                </div>
                <div className="externalInfo">
                  <h3 className="stageTitle" title={preset.name}>{preset.name}</h3>
                  <div className="meta">{preset.subtitle}</div>
                  <code className="asset">{preset.fileName}</code>
                </div>
                <div className="externalActions">
                  {playable && <button type="button" className={pending==='play'+preset.id?'btn mountBusy':'btn'} aria-busy={pending==='play'+preset.id} disabled={switching || loading}
                    onClick={()=>void loadPreset('play',preset)}>{pending==='play'+preset.id?'载入中':'播放整套演出'}</button>}
                  <button
                    type="button"
                    aria-busy={pending==='mount'+preset.id}
                    className={`btn ${isMounted ? 'btn-danger' : 'btn-outline'}${pending==='mount'+preset.id?' mountBusy':''}`}
                    disabled={!packages || switching || loading}
                    onClick={() => handleMountClick(preset)}
                  >
                    {pending==='mount'+preset.id?'载入中':isMounted ? '卸载舞台' : '仅载入场景'}
                  </button>
                </div>
              </article>
            )
          })}
        </div>
        <h3>演出文件 · {library.length} 包</h3>
        {library.map(pack=><PackageFiles key={pack.id} pack={pack} open={()=>void command('externalStage.openFolder',{value:pack.id})}/>)}
      </div>
    </div>
  )
}
