#!/bin/sh

# Prefer an analogue playback device when the machine also exposes HDMI audio.
while IFS= read -r pcm; do
    case "$pcm" in
        *HDMI*|*DisplayPort*|*IEC958*) continue ;;
        *'playback '*)
            address=${pcm%%:*}
            card=${address%-*}
            device=${address#*-}
            card=${card#0}
            device=${device#0}
            for mixer in Master PCM Speaker; do
                amixer -q -c "$card" sset "$mixer" 70% unmute >/dev/null 2>&1 || true
            done
            exec aplay -q -D "plughw:$card,$device" /usr/share/writeros/bell.wav
            ;;
    esac
done </proc/asound/pcm
