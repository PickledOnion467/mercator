"""Least squares without numpy: solves (X^T X) b = X^T y by Gaussian elimination."""
def lstsq(X, y):
    n = len(X[0])
    A = [[sum(r[i] * r[j] for r in X) for j in range(n)] for i in range(n)]
    v = [sum(r[i] * t for r, t in zip(X, y)) for i in range(n)]
    for i in range(n):
        p = max(range(i, n), key=lambda k: abs(A[k][i]))
        A[i], A[p] = A[p], A[i]; v[i], v[p] = v[p], v[i]
        for k in range(i + 1, n):
            f = A[k][i] / A[i][i]
            for j in range(i, n): A[k][j] -= f * A[i][j]
            v[k] -= f * v[i]
    b = [0.0] * n
    for i in reversed(range(n)): b[i] = (v[i] - sum(A[i][j] * b[j] for j in range(i + 1, n))) / A[i][i]
    return b
