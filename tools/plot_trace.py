"""Plot actual host-model output. This figure is not a logic-analyzer capture."""
from pathlib import Path
import csv
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
root = Path(__file__).resolve().parents[1]
rows = list(csv.DictReader((root/'docs/validation/model-trace.csv').open()))
t = [int(r['time_ms'])/1000 for r in rows]
fig, axes = plt.subplots(2,1,figsize=(9,4.8),sharex=True,layout='constrained')
axes[0].plot(t,[int(r['roll_mdeg'])/1000 for r in rows],color='#214d76')
axes[0].set_ylabel('Roll (degrees)')
axes[0].set_title('BalanceGame: host-model trace, controlled 20 ms samples')
axes[1].plot(t,[int(r['hold_ms'])/1000 for r in rows],color='#166d55',label='Continuous hold')
axes[1].axhline(3,color='#a14b3f',linestyle='--',label='3 s requirement')
axes[1].set_ylabel('Hold (seconds)');axes[1].set_xlabel('Model time (seconds)')
axes[1].legend(loc='upper left',fontsize=9)
for axis in axes:
    axis.grid(alpha=.22)
    axis.axvspan(4.90,4.94,color='#c46240',alpha=.18)
axes[0].annotate('Tolerance exit resets hold',xy=(4.92,7),xytext=(5.5,10),
                 arrowprops={'arrowstyle':'->'},fontsize=9)
fig.savefig(root/'docs/lab2/host-trace.png',dpi=170)
