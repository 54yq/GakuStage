// Keep animation and recorder timestamps on the stage clock.
export function transportClock(state) {
  if (state?.examMusic && state.examMusicDuration > 0 && state.audioReady) {
    return { music: true, duration: state.examMusicDuration, time: state.audioTime || 0 }
  }
  return { music: false, duration: state?.duration || 0, time: state?.time || 0 }
}
