import {createServer} from 'node:http'
import {createReadStream,existsSync} from 'node:fs'
import {extname} from 'node:path'
const types={'.html':'text/html; charset=utf-8','.css':'text/css','.js':'text/javascript; charset=utf-8','.webp':'image/webp','.json':'application/json'}
createServer((req,res)=>{
  const url=req.url.split('?')[0]
  const path=url==='/'?'index.html':/^\/(index\.html|design\.css|data\.js|stage\.js)$/.test(url)?url.slice(1):
    /^\/frontend\/covers\/[\w-]+\.webp$/.test(url)||/^\/data\/native-track-catalogs\/[\w-]+\.tracks\.json$/.test(url)?'../..'+url:null
  const file=path&&new URL(path,import.meta.url)
  if(!file||!existsSync(file)){res.writeHead(404).end();return}
  res.writeHead(200,{'Content-Type':types[extname(path)],'Cache-Control':path.endsWith('webp')?'private, max-age=3600':'no-store','Content-Security-Policy':"default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; object-src 'none'"})
  createReadStream(file).pipe(res)
}).listen(41874,'127.0.0.1',()=>console.log('http://127.0.0.1:41874/'))

