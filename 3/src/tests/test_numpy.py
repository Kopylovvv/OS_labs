"""Compare the executable with NumPy. Run with Python 3 and numpy installed."""
import argparse
import json
import random
import subprocess
from pathlib import Path

import numpy as np


def encode(matrix):
    return str(len(matrix)) + '\n' + '\n'.join(
        ' '.join(map(str, row)) for row in matrix) + '\n'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('program')
    parser.add_argument('--docker', help='Run in this already-running container')
    parser.add_argument('--output', help='Optional JSON result file')
    args = parser.parse_args()
    prefix = ['docker', 'exec', '-i', args.docker] if args.docker else []
    rng = random.Random(9)
    cases = [
        [[-7]], [[0]], [[0, 1], [2, 3]],
        [[1, 2, 3], [1, 2, 3], [4, 5, 6]],
        [[6, 1, 1], [4, -2, 5], [2, 8, 7]],
        [[0.5, 1.25], [2, -0.5]],
        np.eye(5).astype(int).tolist(),
        np.zeros((4, 4)).astype(int).tolist(),
    ]
    for n in range(2, 8):
        for _ in range(2):
            cases.append([[rng.randint(-3, 3) for _ in range(n)] for _ in range(n)])
    passed = 0
    maximum_error = 0.0
    for matrix in cases:
        expected = float(np.linalg.det(np.asarray(matrix, dtype=np.float64)))
        for threads in (1, 2, 4, 8):
            result = subprocess.run(
                prefix + [args.program, '-t', str(threads), '-d', '2'],
                input=encode(matrix), text=True, capture_output=True,
                check=True, timeout=120)
            fields = dict(line.split('=', 1) for line in result.stdout.splitlines())
            actual = float(fields['determinant'])
            if not np.isclose(actual, expected, rtol=1e-9, atol=1e-7):
                raise AssertionError((matrix, threads, actual, expected))
            maximum_error = max(maximum_error, abs(actual - expected))
            passed += 1
    summary = dict(numpy_version=np.__version__, matrices=len(cases),
                   comparisons=passed, threads=[1, 2, 4, 8],
                   rtol=1e-9, atol=1e-7, max_absolute_error=maximum_error)
    if args.output:
        Path(args.output).write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    main()
