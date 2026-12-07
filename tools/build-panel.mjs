import { createRequire } from 'node:module'
import { fileURLToPath, pathToFileURL } from 'node:url'
import path from 'node:path'

const stage = fileURLToPath(new URL('../', import.meta.url))
const motion = path.resolve(process.argv[2] || path.join(stage, '../../06_分支和发布准备/GakuMotion-20261126-发布校验/frontend'))
const outDir = path.resolve(process.argv[3] || path.join(stage, 'build/panel/GakuStage.UI'))
const trackDir = path.resolve(process.argv[4] || path.join(stage, 'build/roar-performance'))
const require = createRequire(path.join(motion, 'package.json'))
const { build } = await import(pathToFileURL(require.resolve('vite')).href)
const { default: react } = await import(pathToFileURL(require.resolve('@vitejs/plugin-react')).href)
const { default: tokens } = await import(pathToFileURL(path.join(motion, 'tailwind.config.js')).href)
const tailwind = require('tailwindcss')
const autoprefixer = require('autoprefixer')

await build({
  configFile: false,
  root: path.join(stage, 'frontend'),
  base: './',
  plugins: [react()],
  resolve: {
    alias: {
      '@': path.join(motion, 'src'),
      '@remixicon/react': path.join(motion, 'node_modules/@remixicon/react'),
      react: path.join(motion, 'node_modules/react'),
      'react-dom': path.join(motion, 'node_modules/react-dom'),
    },
  },
  css: {
    postcss: { plugins: [tailwind({ ...tokens, content: [
      path.join(motion, 'src/**/*.{ts,tsx}').replaceAll('\\', '/'),
      path.join(stage, 'frontend/**/*.{ts,tsx}').replaceAll('\\', '/'),
    ] }), autoprefixer()] },
  },
  build: { outDir, emptyOutDir: true, target: 'chrome110' },
})
const { copyFile, cp, readdir } = await import('node:fs/promises')
await copyFile(
  path.join(stage, 'frontend/native_live_stages.json'),
  path.join(outDir, 'native_live_stages.json'),
)
await copyFile(
  path.join(stage, 'frontend/lyrics_zh.json'),
  path.join(outDir, 'lyrics_zh.json'),
).catch(error => { if (error.code !== 'ENOENT') throw error })
await copyFile(path.join(stage, 'include/GakuMotion-LICENSE.txt'), path.join(outDir, 'GakuMotion-LICENSE.txt'))
await cp(path.join(stage, 'frontend/covers'), path.join(outDir, 'covers'), { recursive: true }).catch(error => {
  if (error.code !== 'ENOENT') throw error
})

const trackFiles = await readdir(trackDir).catch(error => {
  if (error.code === 'ENOENT') return []
  throw error
})
for (const file of trackFiles) {
  if (/^env_3d_live_[a-z0-9-]+\.tracks\.json$/.test(file)) {
    await copyFile(path.join(trackDir, file), path.join(outDir, file))
  }
}
