import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.util.Log;

/** One quiet fade-in/fade-out test through Android's mixer. No recording. */
public class RibTone {
    private static native int check();
    private static native int path();
    public static void main(String[] args) throws Exception {
        boolean probe = args.length==1 && "path".equals(args[0]);
        if (probe || (args.length==1 && "check".equals(args[0]))) {
            System.load("/system/lib/hw/audio.primary.default.so");
            int result=probe ? path() : check();
            String file=probe ? "/data/rib-path" : "/data/rib-check";
            java.io.DataOutputStream out=new java.io.DataOutputStream(
                     new java.io.FileOutputStream(file+".tmp"));
            try {
                out.writeBytes(Integer.toString(result));
            } finally {out.close();}
            new java.io.File(file+".tmp").renameTo(new java.io.File(file));
            return;
        }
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
