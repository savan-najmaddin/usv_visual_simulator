import cv2
import numpy as np

RED_LOWER = np.array([0, 100, 100])
RED_UPPER = np.array([10, 255, 255])


def make_mask(image, lower, upper):
    hsv = cv2.cvtColor(image, cv2.COLOR_BGR2HSV)
    return cv2.inRange(hsv, lower, upper)


def find_bounding_box(mask, image):
    img = image.copy()
    contour, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    cv2.drawContours(img, contour, -1, (0,0,255))
    return img, contour


def box_center(box):
    x, y, w, h = box
    return x + w // 2, y + h // 2

def find_center(contours, image):
    for contour in contours:
            if cv2.contourArea(contour)> 100:
                x, y, w, h = cv2.boundingRect(contour)
    
                centre_x = x+(w//2)
                centre_y = y+(h//2)
                cv2.rectangle(image, (x, y), (x + w, y + h), (0, 255, 0), 2)  #blue box   
                cv2.putText(image, f"(x: {centre_x}, y: {centre_y})", (centre_x-40, centre_y),  cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 255, 0), 2)

    return centre_x,centre_y


def draw_detection(image, box, center):
    x, y, w, h = box
    result = image.copy()
    cv2.rectangle(result, (x, y), (x + w, y + h), (0, 255, 0), 2)
    cv2.circle(result, center, 5, (255, 0, 0), -1)
    return result

def distance(left_center, right_center):
    focal_length = 482.5
    baseline = 0.4
    disparity = left_center[0] - right_center[0]
    if disparity == 0:
        return float("inf")
    return focal_length * baseline / disparity



centers = []
for name in ["left", "right"]:
    image = cv2.imread(f"pictures/{name}.png")
    mask = make_mask(image, RED_LOWER, RED_UPPER)
    image_with_box, contours = find_bounding_box(mask, image)

    center = find_center(contours, image_with_box)
    cv2.imwrite(f"{name}_result.png", image_with_box)
    centers.append(center)

left, right = centers
dis = distance(left, right)

print(f"Distance: {dis} m")

cv2.imwrite("test.png", image_with_box)