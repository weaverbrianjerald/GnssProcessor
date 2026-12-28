Extracts of finished runs that the commands of the workbook read.

The answers quote the numbers of these files. Another configuration gives other numbers. The runs are on one machine and
are deleted in time, so the workbook reads the extracts.

THE RUN of lessons 3 to 8

Run             D:/GnssProcessorSupport/runs_rA/_rap_GE10_sim_6 (December 21, 2026): 6 h, 720 epochs, exit code 0, 10 minutes
Configuration   config/golden/golden_sim_refound.json at commit 65fc056. Only the output path and the two thread counts differ.
                At commit 515f052 the file also switches on the earthquake response, the wind-up walk through a network stop,
                and the retry of a station's proof. The records of the product file stay the same (runs_rB/_rap_GE11_sim_6).
Engine          gnss_processor_m1221r50_eq.exe, sha256[:16] 7c01a0ff97a5e6d1
Data            runs/simnet60_quiet_col_24h: 60 simulated stations, May 8, 2024. The run starts at 00:31:00, second of week 261060.

In the commands (Git Bash) RUN is the folder of a run and TRUTH the folder of the simulated data set. The scripts in scripts/
need Python with numpy.

LESSONS 3 AND 4

first_epoch_parameters.txt   log table "parameters as armed" at the first emitted epoch, first two count columns
first_epoch_rows.txt         log table "contributions as armed" at the same epoch, rows with a count
first_epoch_tree.txt         edges and root of the chain's tree at that epoch, per constellation and band
rank_gate.csv                logs/network_estimability.csv: the first six epochs and one summary row of the run
rank_gate.txt                the gate's line at the end of the run and the 14 smallest eigenvalues of the first epoch
first_epoch_products.txt     products.txt up to the end of the first epoch
pivot_changes.txt            the two changes of the clock pivot: E records, pivot events, answer of the built-in user
G05_navigation_record.txt    lines 562 to 569 of BRDC00IGS_R_20241290000_01D_MN.rnx

The two clock directions in rank_gate.csv mix in another ratio in every configuration, because their eigenvalues are equal up
to rounding.

  grep "(parameters as armed): " $RUN/stdout.txt | sed 's/.*armed): //' | cut -c1-88 | sed -n '2,28p'
  grep "(contributions as armed): " $RUN/stdout.txt | sed 's/.*armed): //' | awk '$5+0 > 0 {print $1, $2, $3, $5}'
  awk -F, '$2=="261060.000" {n[$3" "$5]++; r[$3" "$5]=$7} END {for (k in n) print k, n[k], r[k]}' $RUN/logs/network_chain_edges.csv
  grep "rank gate evaluated" $RUN/stdout.txt | sed 's/.*gate): //'
  grep -m1 "estimability\]: TOW" $RUN/stdout.txt | sed 's/.*estimability\]: //'
  head -448 $RUN/products.txt
  grep -E '^E,[0-9]+,[0-9]+,[0-9]+,0,0,1,' $RUN/products.txt
  grep ',PIVOT,handover' $RUN/logs/network_events.csv
  grep 'Datum change' $RUN/stdout.txt

LESSONS 5 TO 8

header_lines.txt             header line of the run, then that of a run on real data (day 147 of 2026, runs_rA/_rap_GE10_n147_6,
                             same engine, config/golden/golden_field_n147_refound.json)
clock_step.csv               C records and L1C P records of products.txt at the seconds 276090, 276120, and 276150
dd_error.csv                 logs/network_dd_fractional.csv less the true integers of TRUTH. A true integer contains the whole
                             cycles of the wind-up at the start of its arc (truth_ambiguities.csv, truth_windup.csv). The last
                             quarter starts at second 277260.
integer_by_hour.csv          the two commands with simnet_wire_integer_consistency.py, their columns E1, WL, and NL. The last
                             column is the share of the L1C, L2W, and L5Q P records with the integer flag 1.
clock_truth.csv              simnet_clock_truth_grade.py. The rows "reference" are the run above. The other rows are runs of
                             October 24, 2026 with the float configuration of that month. They no longer exist. The numbers are
                             in docs/record/refound/SCB_sim_clock_error_bed_2026-10-24.md, sections 7 and 8.
extrapolated_epochs.csv      warnings in the simulator's log at SZZ000SIM, one count per epoch. The data set is of October 1, 2026.
                             The reader of orbit files left out the first epoch of a file until December 1, 2026.

  grep -h -m1 '^S,' $RUN/products.txt
  python scripts/simnet_wire_integer_consistency.py $TRUTH --run $RUN --bands L1C,L2W --systems G \
      --wl --nl --null-mc 500 --start-hms 00:31:00
  python scripts/simnet_wire_integer_consistency.py $TRUTH --run $RUN --bands L1C,L5Q --systems E \
      --wl --nl --null-mc 500 --start-hms 00:31:00
  python scripts/simnet_clock_truth_grade.py --fixture $TRUTH --run $RUN --hours 6
  grep "Position extrapolation" $TRUTH/SZZ000SIM/logs/geometry.log | sed -E 's/.*tow ([0-9.]+):.*/\1/' \
      | awk '{c[int(($1+15)/30)*30]++} END {for (e in c) print e "," c[e]}' | sort -n

The table of question 8.5 has no file here. It comes from two runs of a float user in October 2026, one with the products of a
network in the float configuration and one with perfect corrections. Source:
D:/GnssProcessorSupport/presentation/status_update_2026-10-29/results/t2/metrics.csv, rows est_r and truth_r.

scripts/simnet_amb_integer.py --ref-free also grades the double differences. It leaves the wind-up out of the true integers
and counts its whole cycles as errors. For L1C over all epochs it reads 61.3 and 81.9 %, and dd_error.csv has 73.2 and 87.0 %.

LESSON 9

built_in_user.csv            3D error of the user inside the network run, median by hour, and the minutes to the first of 20
                             epochs in a row with a held integer. Real data: runs_rA/_rap_GE10_n<day>_6, 6 h from 00:00:00.
receivers.csv                17 receivers outside the network. They read its finished corrections and start at 03:00:00. Median
                             3D error of the minutes 60 to 180, and the minutes to the first of 20 epochs in a row with a held
                             integer. With GPS and Galileo: runs_rA/_rap_GS10*. With GPS alone: runs_sra/_rap_SRALuBS9*, of
                             December 18, 2026, engine gnss_processor_m1218sra_eq.exe (sha256[:16] effc9a31889d7cd8).
start_with_network.csv       left panel of the figure: 3D error at WTZZ00DEU on day 147 of 2026, each user from its own first
                             epoch. Runs runs_rA/_rap_GE10_n147_6 and runs_rA/_rap_GS10q0l4_147_wtzz.
clock_against_gfz.csv        study of October 2026 on day 129 of 2024, float configuration: spread of the clocks against the
                             final clocks of GFZ after one mean per constellation and epoch and one per satellite. std_cm is the
                             mean of the satellites' standard deviations, rms_cm the rms of all values. Source:
                             D:/GnssProcessorSupport/presentation/status_update_2026-10-29/results/t3/clock_stats.csv

The runs of lesson 9 from 2026 with GPS and Galileo use the engine above and the configuration of their day:
golden_field_n<day>_refound.json for the days 143 to 147, and the same settings with the stations of the day for the days 153 to
155. The receivers track satellites down to 10 degrees of elevation, the network and the user inside its run down to 15 degrees.

The runs with GPS alone use golden_field_gps_n<day>_refound.json in the same way. It differs from the file above in more than the
constellations.
Its user estimates no gradients of the troposphere, has other tests of the wide lanes, and has other values for the noise of the
wet delay and for the receiver-satellite code bias. Its network tests no whole stations and holds the station positions fixed.

  RAPID_RUNS_ROOT=D:/GnssProcessorSupport/runs_rA python scripts/rapid_arm.py score GE10_n147_6
