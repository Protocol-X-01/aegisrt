# What the AegisRT quantum research measured

I searched the full stored AegisRT conversation in OpenBot, including the research exchanges and their links, and checked both project handoffs and the repository notes. I could identify twelve papers. Three different outcomes recur in the discussion: finding a change between frames, recognizing what an object is, and following an object already identified. Each needs its own benchmark.

## The speed and recognition claims

| Study | Result and its scope |
| --- | --- |
| Ihara, multiple-object tracking | Experiments on D-Wave hardware retained tracking accuracy with a **3 μs reverse-annealing step**. The author also reports over 99% lower time to solution compared with conventional quantum annealing. These figures cover a solver within the tracking process. [Paper and timing definition](https://pmc.ncbi.nlm.nih.gov/articles/PMC12234660/) |
| Wang et al., grayscale motion segmentation | The authors derive an exponential advantage in circuit operations for video already represented in quantum form. They demonstrated moving-region segmentation on **four 4 × 4 grayscale frames** in a 32-qubit simulator. The experiment leaves the time to process ordinary camera footage open. [Experiment](https://link.springer.com/article/10.1140/epjqt/s40507-024-00234-0) |
| Gloria et al., video processing | The authors report **27% lower processing latency**, up to 35% lower compression overhead and 19.6% higher grayscale edge-detection accuracy in simulation. The named comparator for accuracy was a Laplacian filter. I could verify the abstract only, so the hardware and timing baseline behind the 27% figure remain unconfirmed. [IEEE paper](https://doi.org/10.1109/ICCCNP63914.2025.11233277) |
| Yu et al., visual tracking | The theoretical speedup for reading out the final object position is **quadratic**. A larger advantage applies to an intermediate quantum representation under assumptions about the input matrices. [Paper](https://arxiv.org/abs/1807.00476) |
| QuARCS, video anomaly recognition | The authors report **82.80 vs 75.14** on their area-under-the-curve scale for anomaly detection. Their separate urgency-scoring model achieved R² of 0.982. The abstract gives scores for prediction quality. I could verify the abstract only. [IEEE paper](https://doi.org/10.1109/TCE.2024.3440520) · [Authors’ university summary, p. 11](https://kiit.ac.in/wp-content/uploads/2024/11/School-of-Computer-Science-Engg.-Merged.pdf#page=11) |
| Resource-Optimized Quantum Algorithms for Real-Time Video Coding | Against exhaustive encoding decisions, the authors report **22.8% lower decision latency** and **27.4% lower encoding complexity**, with up to 0.18 dB loss in reconstructed image quality. These measure video compression. [Publisher’s results, p. 11](https://www.wpias.edu.pl/ojs/index.php/JAAT/article/download/274/308#page=11) |

## Six other references in the conversation

| Study | What it contributes |
| --- | --- |
| Quantum-walk search in motion | Search performance for marked locations that move in a mathematical model. [Paper](https://doi.org/10.1038/s41598-024-51709-0) |
| Accelerated first detection in discrete-time quantum walks using sharp restarts | Time to first detection in a monitored quantum walk. Here “detection” means reaching a specified site. [Paper](https://doi.org/10.1103/PhysRevResearch.7.023069) |
| A quantum moving target segmentation algorithm based on mean background modeling | A separate proposal for separating moving regions from a video background. [Paper](https://doi.org/10.1007/s11128-024-04578-5) |
| Adiabatic Quantum Computing for Multi Object Tracking | Evaluates associating detections that have already been supplied to the algorithm. [Paper](https://arxiv.org/abs/2202.08837) |
| Quantum algorithm for edge detection in digital grayscale images | Characterizes the circuit cost of finding image edges. [Preprint](https://arxiv.org/abs/2507.06642) |
| Quantum walk search based edge detection of images | Gives a theoretical quadratic search advantage for finding edges. Identifying the objects those edges belong to is a separate task. [Preprint](https://arxiv.org/abs/2510.04420) |

## What the project has measured

The archived AegisRT motion script assumes a 20% time saving, multiplies its baseline by 0.8, and then reports the resulting **1.25×** ratio. The hardware notes also record a 1,000 × 1,000 grid taking about **1.2 s in the quantum simulator versus 10 ms in the classical search**. The notes count a final quantum readout as one probe even though multiple operations precede it. The grid benchmark and the model trained on synthetic bright cells leave outdoor recognition accuracy and camera-to-result latency on Xiaomi or QNX unmeasured.

For the rescue demonstration, a useful comparison would replay the same held-out outdoor recordings of life rings and marked supply crates through each method. A reviewer can label the distinct items before seeing any predictions. Report misses, false alarms and duplicate counts alongside elapsed seconds per minute of video, including decoding, input preparation and result readout. That would show whether a change buys a rescuer time while preserving what they can actually find.
