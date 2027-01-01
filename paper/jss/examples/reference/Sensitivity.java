// Run with JDemetra+ 3.9.0 API and core jars as for Independent.java.
import jdplus.toolkit.base.api.modelling.TransformationType;
import jdplus.toolkit.base.api.processing.*;
import jdplus.toolkit.base.api.timeseries.*;
import jdplus.tramoseats.base.api.tramoseats.TramoSeatsSpec;
import jdplus.tramoseats.base.core.tramoseats.*;
import java.util.*;
import java.nio.file.*;
import java.io.*;

class Sensitivity {
    static double[] load(Path p) throws Exception {
        return Files.readAllLines(p).stream().mapToDouble(Double::parseDouble).toArray();
    }
    static void gas() throws Exception {
        double[] y = load(Path.of("outputs/gas.txt"));
        var levels = TramoSeatsSpec.RSA0;
        var t = levels.getTramo();
        var tx = t.getTransform().toBuilder().function(TransformationType.Log).build();
        var logs = levels.toBuilder().tramo(t.toBuilder().transform(tx).build()).build();
        try (var file = new PrintWriter("build/gas-java.csv")) {
            file.println("scale,n,cut_off,model_changed,theta_initial,theta_final");
            for (var spec : List.of(levels,logs)) {
                for (int n=69; n<=108; n++) {
                    var x=TsData.ofInternal(TsPeriod.quarterly(1960,1),Arrays.copyOf(y,n));
                    var d=TramoSeatsKernel.of(spec,null).process(x,null).getDecomposition();
                    file.printf("%s,%d,%b,%b,%.12f,%.12f%n", spec==levels ? "level" : "log", n,
                                d.isParametersCutOff(), d.isModelChanged(),
                                d.getOriginalModel().theta(1), d.getFinalModel().theta(1));
                }
            }
        }
    }
    static void hierarchy() throws Exception {
        try(var file = new PrintWriter("build/mortality-java.csv")) {
            file.println("preset,n,series,p,d,q,P,D,Q,grade,delta_dec_1976");
            for (var spec : List.of(TramoSeatsSpec.RSA1,TramoSeatsSpec.RSA3)) {
                for (int n=36; n<=72; n+=12) {
                    double[][] sa=new double[3][];
                    int j=0;
                    for (String id : List.of("mdeaths","fdeaths","ldeaths")) {
                        var v=Arrays.copyOf(load(Path.of("build", id+".txt")),n);
                        var x=TsData.ofInternal(TsPeriod.monthly(1974,1),v);
                        var fit=TramoSeatsKernel.of(spec,null).process(x,null);
                        var diagnostics=new ArrayList<ProcDiagnostic>();
                        TramoSeatsFactory.getInstance().fillDiagnostics(diagnostics,fit);
                        var o=fit.getPreprocessing().specification();
                        double[] a=fit.getData("sa",TsData.class).getValues().toArray();
                        sa[j++]=a;
                        file.printf("%s,%d,%s,%d,%d,%d,%d,%d,%d,%s,%.10f%n",
                            spec==TramoSeatsSpec.RSA1 ? "rsa1" : "rsa3", n, id, o.getP(),o.getD(),o.getQ(),
                            o.getBp(),o.getBd(),o.getBq(),ProcDiagnostic.summary(diagnostics),a[35]-a[34]);
                    }
                    int total=0;
                    for(int i=1;i<n;i++) {
                        double direct=sa[2][i]-sa[2][i-1];
                        double indirect=(sa[0][i]+sa[1][i])-(sa[0][i-1]+sa[1][i-1]);
                        if(direct*indirect<0) total++;
                    }
                    System.out.printf("%s n=%d opposite=%d%n",spec==TramoSeatsSpec.RSA1 ? "rsa1" : "rsa3",n,total);
                }
            }
        }
    }
    public static void main(String[] args) throws Exception {
        Locale.setDefault(Locale.ROOT);
        var s=ProcDiagnostic.builder().quality(ProcQuality.Severe).diagnostic("severe").category("test").build();
        var e=ProcDiagnostic.builder().quality(ProcQuality.Error).diagnostic("error").category("test").build();
        System.out.println("Severe first, then Error -> "+ProcDiagnostic.summary(List.of(s,e)));
        System.out.println("Error first, then Severe -> "+ProcDiagnostic.summary(List.of(e,s)));
        gas();
        hierarchy();
    }
}
