import * as React from 'react'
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
    subtitle: '摄影独立场景（已编译内置）',
    source: 'builtin',
    fileName: 'meni-shuki-rush-scene.bundle',
  },
]

export function ExternalStagePage({
  packages,
  command,
  status,
  activeStageId,
  switching,
}: {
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
      name: fileName.replace(/\.(bundle|unity3d)$/i, ''),
      subtitle: '自定义导入舞台包',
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

  const handleMountClick = (preset: ExternalStagePreset) => {
    const isCurrentMounted = loaded && activeStageId === preset.fileName
    if (isCurrentMounted) {
      void command('externalStage.enable', { value: false })
      return
    }
    const targetFile = preset.source === 'builtin' ? '' : preset.id
    void command('externalStage.mount', { value: targetFile })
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
      <div className="panel-card">
        <div className="card-head">
          <div>
            <h2>外部舞台</h2>
            <p className="muted">选择内置或已导入的外部舞台包接入当前摄影场景</p>
          </div>
          <div className="btn-row">
            {statusBadge}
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
              卸载并还原原背景
            </button>
          </div>
        </div>

        <div className="row-between" style={{ marginBottom: 12, flexWrap: 'wrap' }}>
          <div className="filter-bar" style={{ marginBottom: 0 }}>
            <button className={`chip${filter === 'ALL' ? ' active' : ''}`} type="button" onClick={() => setFilter('ALL')}>
              全部 {presets.length}
            </button>
            <button className={`chip${filter === 'builtin' ? ' active' : ''}`} type="button" onClick={() => setFilter('builtin')}>
              内置 {builtinCount}
            </button>
            <button className={`chip${filter === 'imported' ? ' active' : ''}`} type="button" onClick={() => setFilter('imported')}>
              已导入 {importedCount}
            </button>
          </div>
          <div className="search-wrap">
            <input
              type="search"
              value={search}
              onChange={(event) => setSearch(event.target.value)}
              placeholder="搜索外部舞台名称或文件名"
            />
          </div>
        </div>

        {importNotice && <p className="notice" style={{ marginBottom: 12 }}>{importNotice}</p>}
        {failed && (
          <p role="alert" className="notice notice-danger" style={{ marginBottom: 12 }}>
            舞台载入失败，请查看 GakuLoader 日志。
          </p>
        )}

        <div className="stage-grid">
          {filteredPresets.map((preset) => {
            const isSelected = activeStageId === preset.fileName
            const isMounted = isSelected && loaded
            const isMounting = isSelected && loading
            const isBuiltin = preset.source === 'builtin'
            const liveBg = isBuiltin
              ? 'linear-gradient(125deg, #be185d 0%, #ec4899 50%, #fda4af 100%)'
              : 'linear-gradient(125deg, #1e293b 0%, #475569 55%, #94a3b8 100%)'
            const jacketBg = isBuiltin
              ? 'linear-gradient(135deg, #db2777, #f472b6)'
              : 'linear-gradient(135deg, #334155, #64748b)'

            return (
              <article key={preset.id} className={`stage-item${isMounted ? ' active' : ''}`}>
                <div className="cover-hero">
                  <div className="cover-backdrop" style={{ background: liveBg }} />
                  <div className="cover-scrim" />
                  <div className="cover-badges">
                    <span className="mini-tag">{isBuiltin ? '内置' : '已导入'}</span>
                    <span className={`mini-tag${isMounted ? ' mounted' : ' ready'}`}>
                      {isMounted ? '已接入' : '已就绪'}
                    </span>
                  </div>
                  <div className="cover-fg">
                    <div className={`jacket-thumb${isBuiltin ? '' : ' fallback'}`} style={{ background: jacketBg }}>
                      {preset.name.slice(0, 6)}
                    </div>
                    <div className="cover-titles">
                      <h3 className="stage-title">{preset.name}</h3>
                      <p className="stage-sub">{preset.subtitle}</p>
                    </div>
                  </div>
                </div>
                <div className="card-body">
                  <p className="stage-id">{preset.fileName}</p>
                  <button
                    type="button"
                    className={`btn btn-mount${isMounted ? ' mounted' : ''}`}
                    disabled={!packages || switching || loading}
                    onClick={() => handleMountClick(preset)}
                  >
                    {isMounted ? '卸载并还原原背景' : isMounting ? '正在接入…' : '接入当前摄影'}
                  </button>
                </div>
              </article>
            )
          })}
        </div>
      </div>
    </div>
  )
}
