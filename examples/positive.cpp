int sumPositive(int a[], int n) {
    int sum = 0;
    for (int i = 0; i < n; ++i) {
        if (a[i] > 0) {
            sum += a[i];
        }
    }
    return sum;
}

int larger(int a, int b) {
    return a > b ? a : b;
}
