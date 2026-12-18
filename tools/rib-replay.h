/* RAM diagnostic only. A fixed sequence of simultaneous switch closures.
 * Keep simulated history separate from the IRQ driver's physical state. */
static DEFINE_MUTEX(rib_test_lock);
static struct pmic8058_kp rib_sim;
static ssize_t rib_replay_store(struct device *dev, struct device_attribute *attr,
                               const char *buf, size_t count)
{
    struct pmic8058_kp *kp = dev_get_drvdata(dev);
    u16 matrix[PM8058_MAX_ROWS];
    static const u8 pairs[][2] = {
        {0,0}, {14,0}, /* idle, M */
        {25,0}, {25,26}, {26,0}, {26,27}, {27,0}, {27,28}, {28,0},
        {17,0}, {17,25}, /* Shift, Shift+A */
        {9,0}, {9,35} /* right Alt, right Alt+E */
    };
    int i, step;
    if (count != 1 || buf[0] < 'A' || buf[0] >= 'A' + ARRAY_SIZE(pairs))
        return -EINVAL;
    if (!kp || kp->pdata->num_rows != 5 || kp->pdata->num_cols != 7)
        return -ENODEV;
    step = buf[0] - 'A';
    mutex_lock(&rib_test_lock);
    if (!rib_sim.input) {
        rib_sim.input = kp->input;
        rib_sim.keycodes = kp->keycodes;
        rib_sim.pdata = kp->pdata;
        rib_sim.dev = kp->dev;
        memset(rib_sim.keystate, 0xff, sizeof(rib_sim.keystate));
    }
    memset(matrix, 0xff, sizeof(matrix));
    for (i = 0; i < 2 && pairs[step][i]; i++) {
        int pos = pairs[step][i] - 1;
        matrix[pos / 8] &= ~(1U << (pos % 8));
    }
    rib_apply_matrix(&rib_sim, matrix);
    mutex_unlock(&rib_test_lock);
    return count;
}
static DEVICE_ATTR(rib_replay, 0200, NULL, rib_replay_store);
