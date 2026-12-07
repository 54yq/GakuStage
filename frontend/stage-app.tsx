import React, { useEffect, useState } from 'react'
import { createRoot } from 'react-dom/client'
import { ExternalStagePage } from './ExternalStagePage'
import './styles.css'
import { changeStage, currentStageStatus, requestStage } from './app.js'

type StageStatus = { sourceKind: number; mountStatus: number; activeStageId: string }

function ExternalStage() {
  const [stage, setStage] = useState<StageStatus | null>(currentStageStatus)
  const [packages, setPackages] = useState<string[] | null>(null)
  const [error, setError] = useState('')
  const [switching, setSwitching] = useState(false)

  async function refreshPackages() {
    const catalog = await requestStage('stage.packages.list')
    setPackages(catalog.packages)
  }

  useEffect(() => {
    const listener = (event: Event) => setStage((event as CustomEvent<StageStatus>).detail)
    document.addEventListener('stage-status', listener)
    setStage(currentStageStatus())
    void refreshPackages().catch(error => setError(error.message))
    return () => document.removeEventListener('stage-status', listener)
  }, [])

  async function command(action: string, fields: { value?: string | boolean } = {}) {
    setError('')
    try {
      if (action === 'externalStage.openFolder') {
        await requestStage('stage.packages.openFolder')
      } else if (action === 'externalStage.importBundle') {
        await refreshPackages()
      } else if (action === 'externalStage.mount') {
        const fileName = typeof fields.value === 'string' ? fields.value : ''
        setSwitching(true)
        return await changeStage(fileName ? 'stage.mountExternal' : 'stage.mountMeniGeometry',
          fileName ? { fileName } : {}, async () => {
            await requestStage('stage.packages.select', { fileName })
          })
      } else if (action === 'externalStage.enable' && fields.value === false) {
        setSwitching(true)
        return await changeStage('stage.unmount')
      } else return false
      return true
    } catch (error) {
      setError(error instanceof Error ? error.message : String(error))
      return false
    } finally {
      setSwitching(false)
    }
  }

  return (
    <div className="stage-stack">
      {error && <p role="alert" className="notice notice-danger">{error}</p>}
      <ExternalStagePage packages={packages} command={command}
        status={stage?.sourceKind === 2 ? stage.mountStatus : 0}
        activeStageId={stage?.activeStageId ?? ''} switching={switching || stage?.mountStatus === 2} />
    </div>
  )
}

createRoot(document.getElementById('external-stage-root')!).render(<ExternalStage />)
