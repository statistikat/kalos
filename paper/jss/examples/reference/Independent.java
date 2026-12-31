// Optional reference generator. Run at paper/jss with JDemetra+ 3.9.0.
// No Kalos code or fitted parameters are used to produce the reference.
import jdplus.toolkit.base.api.information.GenericExplorable;
import jdplus.toolkit.base.api.processing.ProcDiagnostic;
import jdplus.toolkit.base.api.timeseries.TsData;
import jdplus.toolkit.base.api.timeseries.TsPeriod;
import jdplus.toolkit.base.core.regsarima.regular.RegSarimaModel;
import jdplus.tramoseats.base.api.tramoseats.TramoSeatsSpec;
import jdplus.tramoseats.base.core.tramoseats.TramoSeatsFactory;
import jdplus.tramoseats.base.core.tramoseats.TramoSeatsKernel;
import jdplus.x13.base.api.x13.X13Spec;
import jdplus.x13.base.core.x13.X13Kernel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.stream.Collectors;

class Independent {
    static TsData series(String file, TsPeriod start) throws Exception {
        var y = Files.readAllLines(Path.of(file)).stream()
            .mapToDouble(s -> Double.parseDouble(s.substring(s.lastIndexOf('\t') + 1))).toArray();
        return TsData.ofInternal(start, y);
    }

    static TsData panel(Path file, String id) throws Exception {
        var line = Files.readAllLines(file).stream().filter(s -> s.startsWith(id + "\t"))
            .findFirst().orElseThrow().split("\t");
        var start = TsPeriod.monthly(Integer.parseInt(line[1]), Integer.parseInt(line[2]));
        return TsData.ofInternal(start, Arrays.stream(line[3].split(" "))
            .mapToDouble(Double::parseDouble).toArray());
    }

    static void report(String id, GenericExplorable result, RegSarimaModel fit) {
        var o = fit.specification();
        var orders = String.format("%d %d %d %d %d %d", o.getP(), o.getD(), o.getQ(),
                                   o.getBp(), o.getBd(), o.getBq());
        for (String name : new String[]{"sa", "y_f"}) {
            var data = result.getData(name, TsData.class);
            if (data == null || data.length() == 0) throw new IllegalStateException(id + "/" + name);
            var t = data.getStart();
            var numbers = Arrays.stream(data.getValues().toArray()).mapToObj(Double::toHexString)
                .collect(Collectors.joining(" "));
            System.out.printf("%s\t%s\t%d\t%d\t%d\t%s\t%b\t%s%n", id, name, t.year(),
                t.annualPosition() + 1, data.getAnnualFrequency(), orders,
                fit.getDescription().isLogTransformation(), numbers);
        }
    }

    public static void main(String[] args) throws Exception {
        var panel = Path.of(args[0], "tools", "seats-quality", "series.tsv");
        var gas = series("outputs/gas.txt", TsPeriod.quarterly(1960, 1));
        var air = series("outputs/air.txt", TsPeriod.monthly(1949, 1));
        System.out.println("id\tfield\tyear\tperiod\tfrequency\torders\tlog\tvalues");
        var q = TramoSeatsKernel.of(TramoSeatsSpec.RSA0, null).process(gas, null);
        report("gas", q, q.getPreprocessing());
        var a = X13Kernel.of(X13Spec.RSA2, null).process(air, null);
        report("air", a, a.getPreprocessing());
        var at = TramoSeatsKernel.of(TramoSeatsSpec.RSA1, null).process(panel(panel, "avia_paoc/AT"), null);
        report("austria", at, at.getPreprocessing());
        var cy = TramoSeatsKernel.of(TramoSeatsSpec.RSA5, null).process(panel(panel, "sts_inpr_m/CY"), null);
        report("cyprus", cy, cy.getPreprocessing());
        var industry = TramoSeatsKernel.of(TramoSeatsSpec.RSAfull, null)
            .process(panel(panel, "sts_inpr_m/AT"), null);
        report("industry", industry, industry.getPreprocessing());
        var de = X13Kernel.of(X13Spec.RSA5, null).process(panel(panel, "sts_inpr_m/DE"), null);
        report("germany", de, de.getPreprocessing());

        var stress = series("examples/reference/stress.txt", TsPeriod.monthly(2000, 1));
        var s = TramoSeatsKernel.of(TramoSeatsSpec.RSA0, null).process(stress, null);
        var diagnostics = new ArrayList<ProcDiagnostic>();
        TramoSeatsFactory.getInstance().fillDiagnostics(diagnostics, s);
        var irr = diagnostics.stream().filter(d -> d.getDiagnostic().equals("irregular variance"))
            .findFirst().orElseThrow();
        if (!irr.getQuality().toString().equals("Bad")) throw new AssertionError("Expected Bad");
        System.out.println("stress\t" + irr.getQuality() + "\t2000\t1\t12\tNA\tNA\t" +
                           Double.toHexString(irr.getValue()));

        var shortSeries = series("examples/reference/kosovo.tsv", TsPeriod.monthly(2025, 1));
        var shortFit = TramoSeatsKernel.of(TramoSeatsSpec.RSA0, null).process(shortSeries, null);
        if (shortFit != null && shortFit.isValid()) throw new AssertionError("Unexpected paired fit");
        System.out.println("kosovo\tunavailable\t2025\t1\t12\tNA\tNA\tNA");
    }
}
