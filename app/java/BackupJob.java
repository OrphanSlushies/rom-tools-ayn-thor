package com.romtools.thor;

import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.app.job.JobService;
import android.content.ComponentName;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.os.IBinder;
import android.os.Parcel;
import java.io.File;

/* The only Java in ROM Tools: Android starts scheduled work through a class. Everything else is C; the backup itself
   is thor-backup.sh. Compiled into app/java/classes.dex by tools/mkdex.sh, which has to be run after a change here. */
public final class BackupJob extends JobService {
    private static final int ID = 7001;

    /* about once an hour while charging; the script decides whether there is anything to do (screen off, 6 hours) */
    @Override
    public boolean onStartJob(JobParameters p) {
        try {
            File s = new File(getFilesDir(), "backup/thor-backup.sh");
            if (s.exists()) { root("setsid sh " + s.getPath() + " auto > /dev/null 2>&1 < /dev/null &"); }
        } catch (Throwable t) { }
        return false;
    }

    @Override
    public boolean onStopJob(JobParameters p) { return false; }

    /* the Thor's own service (AYN) runs a command as root and gives back the first line it prints */
    private static String root(String command) throws Exception {
        IBinder b = (IBinder) Class.forName("android.os.ServiceManager").getMethod("getService", String.class).invoke(null, "PServerBinder");
        if (b == null) { return null; }
        Parcel in = Parcel.obtain(), out = Parcel.obtain();
        try {
            in.writeStringArray(new String[] { command, "1" });
            if (!b.transact(0, in, out, 0)) { return null; }
            byte[] r = out.createByteArray();
            return r == null ? "" : new String(r, "UTF-8").trim();
        } finally { in.recycle(); out.recycle(); }
    }

    /* called from C: root <command> | schedule 1/0 | apps (package TAB name, one per line). null = it did not work */
    public static String call(Context c, String what, String arg) {
        try {
            if (what.equals("root")) { return root(arg); }
            if (what.equals("schedule")) {
                JobScheduler js = (JobScheduler) c.getSystemService(Context.JOB_SCHEDULER_SERVICE);
                if (arg.equals("0")) { js.cancel(ID); return "off"; }
                for (JobInfo i : js.getAllPendingJobs()) { if (i.getId() == ID) { return "on"; } }
                JobInfo.Builder b = new JobInfo.Builder(ID, new ComponentName(c, BackupJob.class));
                b.setPeriodic(3600000L).setRequiresCharging(true).setPersisted(true);
                return js.schedule(b.build()) == JobScheduler.RESULT_SUCCESS ? "on" : null;
            }
            if (what.equals("apps")) {
                PackageManager pm = c.getPackageManager();
                StringBuilder s = new StringBuilder();
                for (ApplicationInfo a : pm.getInstalledApplications(0)) {
                    if ((a.flags & ApplicationInfo.FLAG_SYSTEM) != 0) { continue; }
                    s.append(a.packageName).append('\t').append(String.valueOf(pm.getApplicationLabel(a)).replaceAll("[\\p{Cntrl}\\ud800-\\udfff]", " ").trim()).append('\n');
                }
                return s.toString();
            }
        } catch (Throwable t) { }
        return null;
    }
}
