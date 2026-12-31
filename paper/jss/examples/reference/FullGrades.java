// Regenerate the individual grades with the JDemetra+ 3.9.0 API and core jars on the classpath.
import jdplus.toolkit.base.api.processing.ProcDiagnostic;
import jdplus.toolkit.base.api.timeseries.TsData;
import jdplus.toolkit.base.api.timeseries.TsPeriod;
import jdplus.tramoseats.base.api.tramoseats.TramoSeatsSpec;
import jdplus.tramoseats.base.core.tramoseats.TramoSeatsFactory;
import jdplus.tramoseats.base.core.tramoseats.TramoSeatsKernel;
import jdplus.x13.base.api.x13.X13Spec;
import jdplus.x13.base.core.x13.X13Factory;
import jdplus.x13.base.core.x13.X13Kernel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

// Extend the panel loop from persephone3/tools/seats-quality/Reference.java
// to emit every individual diagnostic with its original JDemetra+ label.
class FullGrades {
    static void report(String id, List<ProcDiagnostic> diagnostics) {
        for (var test : diagnostics) {
            System.out.printf("%s\t%s\t%s%n", id, test.getDiagnostic(), test.getQuality());
        }
    }

    public static void main(String[] args) throws Exception {
        for (String line : Files.readAllLines(Path.of(args[0], "tools", "seats-quality", "series.tsv"))) {
            var fields = line.split("\t");
            var start = TsPeriod.monthly(Integer.parseInt(fields[1]), Integer.parseInt(fields[2]));
            var data = TsData.ofInternal(start, Arrays.stream(fields[3].split(" "))
                                         .mapToDouble(Double::parseDouble).toArray());
            var presets = List.of("rsa0", "rsa1", "rsa2", "rsa3", "rsa4", "rsa5", "rsafull");
            int index = 0;
            for (var spec : List.of(TramoSeatsSpec.RSA0, TramoSeatsSpec.RSA1, TramoSeatsSpec.RSA2,
                                    TramoSeatsSpec.RSA3, TramoSeatsSpec.RSA4, TramoSeatsSpec.RSA5,
                                    TramoSeatsSpec.RSAfull)) {
                var diagnostics = new ArrayList<ProcDiagnostic>();
                var result = TramoSeatsKernel.of(spec, null).process(data, null);
                TramoSeatsFactory.getInstance().fillDiagnostics(diagnostics, result);
                var name = presets.get(index++);
                report(fields[0] + "/perTramo/" + name, diagnostics);
            }
            var names = List.of("rsa0", "rsa1", "rsa2c", "rsa3", "rsa4", "rsa5c");
            index = 0;
            for (var spec : List.of(X13Spec.RSA0, X13Spec.RSA1, X13Spec.RSA2,
                                    X13Spec.RSA3, X13Spec.RSA4, X13Spec.RSA5)) {
                var diagnostics = new ArrayList<ProcDiagnostic>();
                var result = X13Kernel.of(spec, null).process(data, null);
                X13Factory.getInstance().fillDiagnostics(diagnostics, result);
                report(fields[0] + "/perX13/" + names.get(index++), diagnostics);
            }
        }
    }
}
