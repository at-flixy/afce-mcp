numbers = [4, -3, 2, 0, 7]
total = 0
for number in numbers:
    if number == 0:
        break
    if number < 0:
        continue
    total += number
print("Сумма", total)
