import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.util.Log;

/** One quiet fade-in/fade-out test through Android's mixer. No recording. */
public class RibTone {
    private static native int check();
    private static native int path();
    /** play SECONDS LEVEL: 440 Hz at 44100, so that the mixer has to convert. */
    private static void play(int seconds, int level) throws Exception {
        int rate=44100;
        int size=AudioTrack.getMinBufferSize(rate,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT);
        AudioTrack track=new AudioTrack(AudioManager.STREAM_MUSIC,rate,AudioFormat.CHANNEL_OUT_STEREO,
            AudioFormat.ENCODING_PCM_16BIT,size*2,AudioTrack.MODE_STREAM);
        short[] pcm=new short[2*rate/10];
        track.play();
        long start=System.nanoTime();
        for (int i=0, block=0; block<seconds*10; block++) {
            for (int k=0; k<pcm.length; k+=2, i++)
                pcm[k]=pcm[k+1]=(short)(level*Math.sin(2*Math.PI*440*i/rate));
            track.write(pcm,0,pcm.length);
        }
        long ms=(System.nanoTime()-start)/1000000;
        System.out.println("TONE level="+level+" ms="+ms+" played="+track.getPlaybackHeadPosition()*1000L/rate);
        track.stop();
        track.release();
    }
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
        if (args.length==3 && "play".equals(args[0])) {
            play(Integer.parseInt(args[1]),Integer.parseInt(args[2]));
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
