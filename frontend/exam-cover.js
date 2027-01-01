// Exam scenes have no Live jackets. Share the normal 16:9 image and hero compositor.
const palettes = [
 ['#181455','#8654ec','#64efff'], ['#458ecd','#a9e8ff','#fbf4cf'],
 ['#291442','#e33487','#ffc765'], ['#20345b','#427ba5','#bafffc'],
 ['#252149','#926ae1','#ffbfdd'], ['#1267a7','#3bd4e3','#fff5ae'],
 ['#714883','#fa917e','#fff1bb']
]
const repeat=(n,draw)=>Array.from({length:n},(_,i)=>draw(i)).join('')
export function examCover(id){
 const index=id.includes('courtyard')?1:id.includes('hifstage')?2:
   id.includes('_prod_')?3+Number(id.split('audition-')[1].slice(0,2)):0
 const tint=id.endsWith('evening')?6:id.includes('courtyard-00-01')?5:
   id.endsWith('-exam-final02')?0:id.endsWith('-exam-easy')?3:
   id.endsWith('-exam-hard')?4:id.endsWith('-exam-veryhard')?2:index
 const [dark,mid,light]=palettes[tint]
 const school=index===1
 const indoor=index===3||index===4
 const emblem=index===2?'H.I.F':school?'': 'N.I.A'
 const scene=school?
   '<path fill="#efe6d6" d="M0 130H800V390H0Z"/>'+
   repeat(3,j=>repeat(18,i=>'<rect x="'+(i*46)+'" y="'+(151+j*65)+'" width="33" height="47" fill="#6393b5"/>'))+
   '<path fill="#fff6e4" d="M328 375V90L400 35L472 90V375Z"/><circle cx="400" cy="121" r="30" fill="#577990"/><path stroke="white" stroke-width="4" d="M400 99V121L416 130"/>'+
   repeat(12,i=>'<circle cx="'+(i<6?i*52:800-(i-6)*52)+'" cy="'+(255+35*Math.sin(i))+'" r="67" fill="'+(i%2?'#539f84':'#7bc585')+'"/>'):
   repeat(13,i=>'<rect x="'+(i*65-9)+'" y="'+(indoor?0:175+60*Math.sin(i))+'" width="38" height="350" fill="'+dark+'" opacity=".58"/>')+
   '<path fill="'+dark+'" stroke="'+light+'" stroke-width="4" d="M200 300V97H600V300Z"/>'+
   repeat(5,i=>'<rect x="'+(290+i*9)+'" y="'+(86+i*9)+'" width="'+(220-i*18)+'" height="'+(220-i*18)+'" transform="rotate(45 400 196)" stroke="'+mid+'" fill="none" opacity=".65"/>')+
   '<text x="400" y="220" fill="white" text-anchor="middle" font-family="Arial" font-size="65" font-weight="900" letter-spacing="9">'+emblem+'</text>'
 const svg='<svg xmlns="http://www.w3.org/2000/svg" width="800" height="450"><defs>'+
   '<linearGradient id="sky" x2="0" y2="1"><stop stop-color="'+dark+'"/><stop offset=".72" stop-color="'+mid+'"/><stop offset="1" stop-color="'+light+'"/></linearGradient>'+
   '<linearGradient id="ray" x2="0" y2="1"><stop stop-color="white" stop-opacity=".7"/><stop offset="1" stop-color="'+light+'" stop-opacity="0"/></linearGradient></defs>'+
   '<rect width="800" height="450" fill="url(#sky)"/>'+scene+
   '<path fill="'+dark+'" d="M0 336H800V450H0Z"/>'+
   repeat(4,i=>'<ellipse cx="400" cy="'+(380-i*11)+'" rx="'+(330-i*12)+'" ry="37" fill="'+dark+'" stroke="'+light+'" stroke-width="3"/>')+
   repeat(8,i=>'<path transform="translate('+(i*110+15)+' 0) skewX('+((3.5-i)*(index+4))+')" fill="url(#ray)" d="M0 0H12L85 415H-73Z"/>')+
   repeat(54,i=>'<circle cx="'+(i*117%800)+'" cy="'+(i*i*31%417)+'" r="'+(i%3+1)+'" fill="white" opacity=".65"/>')+'</svg>'
 return 'data:image/svg+xml,'+encodeURIComponent(svg).replaceAll("'","%27")
}
