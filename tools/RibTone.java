import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.util.Log;

/** One quiet fade-in/fade-out test through Android's mixer. No recording. */
public class RibTone {
    public static void main(String[] args) throws Exception {
        int rate = 48000;
        int n = 24000;
        short[] pcm = new short[n*2];
        for (int i=0; i<n; i++) {
            double gain = Math.min(1.0, Math.min(i, n-i)/1200.0);
            pcm[2*i] = pcm[2*i+1] = (short)(2800*gain*Math.sin(2*Math.PI*523.25*i/rate));
        }
        AudioTrack track = new AudioTrack(AudioManager.STREAM_MUSIC,rate,
            AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT,
            pcm.length*2, AudioTrack.MODE_STATIC);
        try {
            int wrote=track.write(pcm,0,pcm.length);
            track.play();
            Thread.sleep(800);
            Log.i("RibAudio","tone shorts="+wrote+" played="+track.getPlaybackHeadPosition());
            track.stop();
        } finally {track.release();}
    }
}
